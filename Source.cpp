#include <algorithm>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

class IniError : public std::runtime_error {
public:
    explicit IniError(const std::string& msg) : std::runtime_error(msg) {}
};

class FileError : public IniError {
public:
    explicit FileError(const std::string& path)
        : IniError("Ошибка при работе с файлом: " + path) {}
};

class SyntaxError : public IniError {
    int line_;
public:
    SyntaxError(const std::string& msg, int line)
        : IniError("Синтаксическая ошибка в строке " + std::to_string(line) + ": " + msg),
          line_(line) {}
    int line() const { return line_; }
};

class SectionNotFoundError : public IniError {
public:
    SectionNotFoundError(const std::string& name, std::vector<std::string> available)
        : IniError(BuildMessage(name, available)) {}
private:
    static std::string BuildMessage(const std::string& name,
                                    const std::vector<std::string>& available) {
        std::string msg = "Секция \"" + name + "\" не найдена.";
        if (!available.empty()) {
            msg += " Существующие секции: ";
            for (size_t i = 0; i < available.size(); ++i) {
                if (i) msg += ", ";
                msg += available[i];
            }
        }
        return msg;
    }
};

class ValueNotFoundError : public IniError {
public:
    ValueNotFoundError(const std::string& section, const std::string& name,
                       std::vector<std::string> available)
        : IniError(BuildMessage(section, name, available)) {}
private:
    static std::string BuildMessage(const std::string& section, const std::string& name,
                                    const std::vector<std::string>& available) {
        std::string msg = "В секции \"" + section + "\" нет переменной \"" + name + "\".";
        if (!available.empty()) {
            msg += " Переменные этой секции: ";
            for (size_t i = 0; i < available.size(); ++i) {
                if (i) msg += ", ";
                msg += available[i];
            }
        }
        return msg;
    }
};

class BadCastError : public IniError {
public:
    BadCastError(const std::string& section, const std::string& name,
                 const std::string& raw, const std::string& type)
        : IniError("Значение \"" + raw + "\" переменной \"" + section + "." + name +
                   "\" не является " + type) {}
};

std::string Trim(const std::string& s) {
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

std::string StripComment(const std::string& line) {
    size_t pos = line.find(';');
    return (pos == std::string::npos) ? line : line.substr(0, pos);
}

class ini_parser {
public:
    explicit ini_parser(const std::string& filename) {
        std::ifstream file(filename);
        if (!file.is_open()) throw FileError(filename);

        std::string current_section;
        std::string line;
        int line_num = 0;

        while (std::getline(file, line)) {
            ++line_num;
            std::string code = Trim(StripComment(line));
            if (code.empty()) continue;

            if (code.front() == '[') {
                if (code.back() != ']')
                    throw SyntaxError("ожидалась закрывающая ']'", line_num);
                std::string name = Trim(code.substr(1, code.size() - 2));
                if (name.empty())
                    throw SyntaxError("пустое имя секции", line_num);
                current_section = name;
                data_[name];
            } else if (code.find('=') != std::string::npos) {
                if (current_section.empty())
                    throw SyntaxError("переменная вне секции", line_num);
                size_t eq = code.find('=');
                std::string key = Trim(code.substr(0, eq));
                std::string value = Trim(code.substr(eq + 1));
                if (key.empty())
                    throw SyntaxError("пустое имя переменной", line_num);
                data_[current_section][key] = value;
            } else {
                throw SyntaxError("непонятная строка: \"" + code + "\"", line_num);
            }
        }

        if (file.bad()) throw FileError(filename);
    }

    template <typename T>
    T get_value(const std::string& path) const {
        size_t dot = path.find('.');
        if (dot == std::string::npos || dot == 0 || dot + 1 == path.size())
            throw IniError("Некорректный путь \"" + path + "\". Ожидается формат: секция.переменная");

        std::string section = path.substr(0, dot);
        std::string name = path.substr(dot + 1);

        auto sec_it = data_.find(section);
        if (sec_it == data_.end()) {
            std::vector<std::string> available;
            for (const auto& s : data_) available.push_back(s.first);
            throw SectionNotFoundError(section, std::move(available));
        }

        auto& vars = sec_it->second;
        auto var_it = vars.find(name);
        if (var_it == vars.end()) {
            std::vector<std::string> available;
            for (const auto& v : vars) available.push_back(v.first);
            throw ValueNotFoundError(section, name, std::move(available));
        }

        return Convert<T>(section, name, var_it->second);
    }

private:
    std::map<std::string, std::map<std::string, std::string>> data_;

    template <typename T>
    static T Convert(const std::string& section, const std::string& name,
                     const std::string& raw) {
        if constexpr (std::is_same_v<T, std::string>) {
            return raw;
        } else {
            std::istringstream iss(raw);
            T value;
            iss >> value;
            if (iss.fail() || !iss.eof())
                throw BadCastError(section, name, raw, TypeName<T>());
            return value;
        }
    }

    template <typename T>
    static std::string TypeName() {
        if constexpr (std::is_same_v<T, int>) return "целым числом";
        else if constexpr (std::is_same_v<T, double>) return "числом";
        else return "значением запрошенного типа";
    }
};

int main() {
    try {
        ini_parser parser("config.ini");

        auto var1 = parser.get_value<double>("Section1.var1");
        auto var2 = parser.get_value<std::string>("Section1.var2");
        auto mode = parser.get_value<int>("Section2.var1");

        std::cout << "Section1.var1 = " << var1 << "\n"
                  << "Section1.var2 = \"" << var2 << "\"\n"
                  << "Section2.var1 = " << mode << "\n";
    } catch (const IniError& e) {
        std::cerr << "Ошибка: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}
