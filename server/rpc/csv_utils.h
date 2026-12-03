#ifndef CSV_UTILS_H
#define CSV_UTILS_H

#include <istream>
#include <string>
#include <vector>

std::string escapeCSV(const std::string& text);
bool readCSVRecord(std::istream& file, std::vector<std::string>& fields);

#endif
