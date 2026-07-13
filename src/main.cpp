#include "ProxyServer.hpp"
#include "Logger.hpp"
#include <csignal>
#include <iostream>
#include <memory>
#include <string>

// Global pointer to allow signal handler to trigger graceful shutdown
std::unique_ptr<ProxyServer> g_server = nullptr;

void signalHandler(int signum) {
    LOG_INFO("Interrupt signal (" << signum << ") received. Initiating shutdown...");
    if (g_server) {
        g_server->stop();
    }
}

void printBanner() {
    std::cout << "\033[35m"; // Magenta color
    std::cout << "=====================================================================\n";
    std::cout << "    _   _   _ _____ ___ ____ ____    _    _   _ ___ _______     __\n";
    std::cout << "   / \\ | \\ | |_   _|_ _/ ___|  _ \\  / \\  \\ \\ / /_ _|_   _\\ \\   / /\n";
    std::cout << "  / _ \\|  \\| | | |  | | |  _| |_) |/ _ \\  \\ V / | |  | |  \\ \\ / / \n";
    std::cout << " / ___ \\ |\\  | | |  | | |_| |  _ <___   |  | |  | |  | |   \\ V /  \n";
    std::cout << "/_/   \\_\\_| \\_| |_| |___\\____|_| \\_\\  /_/  |_| |___| |_|    \\_/   \n";
    std::cout << "                                                                  \n";
    std::cout << "   High-Performance Multi-threaded C++ HTTP/HTTPS Proxy Server    \n";
    std::cout << "=====================================================================\n";
    std::cout << "\033[0m"; // Reset color
}

int main(int argc, char* argv[]) {
    printBanner();

    int port = 8080;
    size_t threadPoolSize = 8;
    size_t cacheCapacity = 100;

    // Parse command line arguments
    if (argc > 1) {
        std::string arg1 = argv[1];
        if (arg1 == "-h" || arg1 == "--help") {
            std::cout << "Usage: " << argv[0] << " [port] [thread_pool_size] [cache_capacity]\n"
                      << "Default: port=8080, thread_pool_size=8, cache_capacity=100\n";
            return 0;
        }
        try {
            port = std::stoi(arg1);
        } catch (...) {
            std::cerr << "Invalid port argument. Using default 8080.\n";
        }
    }
    if (argc > 2) {
        try {
            threadPoolSize = std::stoul(argv[2]);
        } catch (...) {
            std::cerr << "Invalid thread pool size argument. Using default 8.\n";
        }
    }
    if (argc > 3) {
        try {
            cacheCapacity = std::stoul(argv[3]);
        } catch (...) {
            std::cerr << "Invalid cache capacity argument. Using default 100.\n";
        }
    }

    // Set up signal handling
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);
    // Ignore SIGPIPE to prevent crash when writing to a socket closed by client
    std::signal(SIGPIPE, SIG_IGN);

    LOG_INFO("Config: Port = " << port 
             << " | Threads = " << threadPoolSize 
             << " | Cache Capacity = " << cacheCapacity);

    try {
        g_server = std::make_unique<ProxyServer>(port, threadPoolSize, cacheCapacity);
        g_server->start();
    } catch (const std::exception& e) {
        LOG_ERROR("Fatal exception occurred during runtime: " << e.what());
        return 1;
    }

    LOG_INFO("Proxy server has shut down cleanly. Goodbye!");
    return 0;
}
