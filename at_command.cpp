#include <iostream>
#include <string>
#include <cstring>
#include <chrono>
#include <fcntl.h>
#include <unistd.h>
#include <termios.h>
#include <sys/select.h>

class SerialPort {
private:
    int fd;
    std::string port;

public:
    SerialPort(const std::string& portName) : port(portName), fd(-1) {}

    ~SerialPort() {
        if (fd != -1) {
            close(fd);
        }
    }

    bool open() {
        fd = ::open(port.c_str(), O_RDWR | O_NOCTTY | O_SYNC);
        if (fd < 0) {
            std::cerr << "Cant open port: " << port << std::endl;
            return false;
        }

        struct termios tty;
        if (tcgetattr(fd, &tty) != 0) {
            std::cerr << "Cant get serial port configuration" << std::endl;
            close(fd);
            fd = -1;
            return false;
        }

        cfsetospeed(&tty, B115200);
        cfsetispeed(&tty, B115200);

        tty.c_cflag = (tty.c_cflag & ~CSIZE) | CS8;     // 8-bit chars
        tty.c_iflag &= ~IGNBRK;                          // disable break processing
        tty.c_lflag = 0;                                 // no signaling chars, no echo, no canonical processing
        tty.c_oflag = 0;                                 // no remapping, no delays
        tty.c_cc[VMIN]  = 0;                             // read doesn't block
        tty.c_cc[VTIME] = 5;                             // 0.5 seconds read timeout

        tty.c_iflag &= ~(IXON | IXOFF | IXANY);         // shut off xon/xoff ctrl
        tty.c_cflag |= (CLOCAL | CREAD);                // ignore modem controls, enable reading
        tty.c_cflag &= ~(PARENB | PARODD);              // shut off parity
        tty.c_cflag &= ~CSTOPB;
        tty.c_cflag &= ~CRTSCTS;

        if (tcsetattr(fd, TCSANOW, &tty) != 0) {
            std::cerr << "Cant configure serial port" << std::endl;
            close(fd);
            fd = -1;
            return false;
        }

        std::cout << "Connected to " << port << " successfully!" << std::endl;
        return true;
    }

    bool sendCommand(const std::string& command) {
        if (fd < 0) {
            std::cerr << "Error: Port not open" << std::endl;
            return false;
        }

        std::string cmdWithCRLF = command + "\r\n";
        ssize_t written = write(fd, cmdWithCRLF.c_str(), cmdWithCRLF.length());
        
        if (written < 0) {
            std::cerr << "Error: Cannot send command" << std::endl;
            return false;
        }

        return true;
    }

    std::string readResponse(int timeoutMs = 2000) {
        if (fd < 0) {
            return "";
        }

        std::string response;
        char buffer[256];
        fd_set readfds;
        struct timeval timeout;
        
        auto startTime = std::chrono::steady_clock::now();
        
        while (true) {
            FD_ZERO(&readfds);
            FD_SET(fd, &readfds);
            
            timeout.tv_sec = 0;
            timeout.tv_usec = 100000; // 100ms
            
            int ret = select(fd + 1, &readfds, NULL, NULL, &timeout);
            
            if (ret > 0) {
                int n = read(fd, buffer, sizeof(buffer) - 1);
                if (n > 0) {
                    buffer[n] = '\0';
                    response += buffer;
                    
                    if (response.find("OK") != std::string::npos || 
                        response.find("ERROR") != std::string::npos) {
                        break;
                    }
                }
            }
            
            auto currentTime = std::chrono::steady_clock::now();
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                currentTime - startTime).count();
            
            if (elapsed >= timeoutMs) {
                break;
            }
        }
        
        return response;
    }

    bool isOpen() const {
        return fd != -1;
    }
};

void printHelp() {
    std::cout << "\n=== AT Command Tool ===" << std::endl;
    std::cout << "Command:" << std::endl;
    std::cout << "  - Enter AT command to send (e.g., AT, ATI, AT+CPIN?)" << std::endl;
    std::cout << "  - 'help' - Show help" << std::endl;
    std::cout << "  - 'quit' or 'exit' - Exit the program" << std::endl;
    std::cout << "========================\n" << std::endl;
}

int main(int argc, char* argv[]) {
    std::string portName = "/dev/ttyUSB2";
    
    if (argc > 1) {
        portName = argv[1];
    }

    std::cout << "AT Command Tool - Connected to " << portName << std::endl;
    
    SerialPort serial(portName);
    
    if (!serial.open()) {
            std::cerr << "Is the port correct (check with: ls /dev/ttyUSB*)" << std::endl;
        return 1;
    }

    printHelp();

    std::string command;
    while (true) {
        std::cout << "AT> ";
        std::getline(std::cin, command);

        command.erase(0, command.find_first_not_of(" \t\n\r"));
        command.erase(command.find_last_not_of(" \t\n\r") + 1);

        if (command.empty()) {
            continue;
        }

        if (command == "quit" || command == "exit") {
            break;
        }

        if (command == "help") {
            printHelp();
            continue;
        }

        std::cout << "Send: " << command << std::endl;
        if (serial.sendCommand(command)) {
            std::string response = serial.readResponse();
            if (!response.empty()) {
                std::cout << "Receive:\n" << response << std::endl;
            } else {
                std::cout << "(No response)" << std::endl;
            }
        }
    }

    return 0;
}
