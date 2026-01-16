#ifndef CUSTOMAPI_H
#define CUSTOMAPI_H

#include <string>

class CustomAPI {
public:
    CustomAPI();
    ~CustomAPI();

    void initialize();
    std::string getData();
    void processData(const std::string& data);
};

#endif // CUSTOMAPI_H
