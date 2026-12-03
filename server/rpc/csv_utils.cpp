#include "csv_utils.h"
#include <stdexcept>

// Them dau ngoac kep de ten co dau phay van ghi dung vao CSV.
std::string escapeCSV(const std::string& text) {
    std::string result = "\"";
    for (std::size_t i = 0; i < text.size(); i++) {
        if (text[i] == '"') {
            result += '"';
        }
        result += text[i];
    }
    result += '"';
    return result;
}

// Doc tung ky tu vi dau phay nam trong ngoac kep khong tach cot.
bool readCSVRecord(std::istream& file, std::vector<std::string>& fields) {
    fields.clear();
    std::string field;
    bool insideQuotes = false;
    bool closedQuotes = false;
    bool hasData = false;
    char ch;

    while (file.get(ch)) {
        hasData = true;
        if (insideQuotes) {
            if (ch == '"') {
                if (file.peek() == '"') {
                    file.get();
                    field += '"';
                } else {
                    insideQuotes = false;
                    closedQuotes = true;
                }
            } else {
                field += ch;
            }
        } else if (ch == ',' || ch == '\n' || ch == '\r') {
            fields.push_back(field);
            field.clear();
            closedQuotes = false;
            if (ch != ',') {
                if (ch == '\r' && file.peek() == '\n') {
                    file.get();
                }
                return true;
            }
        } else if (ch == '"' && field.empty() && !closedQuotes) {
            insideQuotes = true;
        } else {
            if (closedQuotes || ch == '"') {
                throw std::runtime_error("Database CSV sai dau ngoac kep");
            }
            field += ch;
        }
    }

    if (file.bad()) {
        throw std::runtime_error("Khong doc duoc database CSV");
    }
    if (insideQuotes) {
        throw std::runtime_error("Database CSV thieu dau ngoac kep dong");
    }
    if (!hasData) {
        return false;
    }
    fields.push_back(field);
    return true;
}
