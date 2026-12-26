//
// Created by peter on 7/18/24.
//

#include "utils/command_line.h"

#include <cstdlib>

long ParseLong(char *string) {
    return strtol(string, nullptr, 10);
}

double ParseDouble(char *string) {
    return strtod(string, nullptr);
}
