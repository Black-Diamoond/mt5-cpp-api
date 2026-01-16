#include "../include/CustomAPI.h"
#include <iostream>

CustomAPI::CustomAPI() {
    std::cout << "[API] Constructor called" << std::endl;
}

CustomAPI::~CustomAPI() {
    std::cout << "[API] Destructor called" << std::endl;
}

void CustomAPI::initialize() {
    std::cout << "[API] Initializing system..." << std::endl;
}

std::string CustomAPI::getData() {
    return "Sample Data from API";
}

void CustomAPI::processData(const std::string& data) {
    std::cout << "[API] Processing: " << data << std::endl;
}
