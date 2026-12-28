#pragma once
#include <string>
/** Test mode only: serves the one computer named in /app0/test.txt on port 9977. run: carries out the control lines it sends.
    Returns false when the port cannot be opened; otherwise it does not return. */
bool p8_remote(void (*run)(const std::string& lines));
