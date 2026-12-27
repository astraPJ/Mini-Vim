#include <fstream>
#include <stdexcept>
#include <system_error>
#include <utility>

#include "Buffer.hpp"

namespace sjtu {

Buffer::Buffer(const std::filesystem::path& path)
    : path_(path), lines_{""}, modified_(false), trailing_newline_(false) {
    //从path指向的文件构造Buffer,你需要打开文件并且把文件内容填充进Buffer,并正确初始化一些状态.
    //注意path可能为空的边界情况
    if (path_.empty()) {
        //没有路径时创建无名缓冲区:只有一行空行,还没有对应任何文件
        return;
    }

    std::error_code error;
    if (!std::filesystem::exists(path_, error)) {
        //路径还不存在(例如刚输入的新文件名):从空缓冲区开始,第一次保存时创建文件
        return;
    }

    std::ifstream input(path_, std::ios::binary);
    if (!input.is_open()) {
        throw std::runtime_error("Cannot open file: " + path_.string());
    }

    lines_.clear();
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        lines_.push_back(std::move(line));
    }

    //getline会吞掉末尾换行,这里单独记下原文件是否以换行结尾,
    //这样"没有编辑就保存"时不会凭空多出或少掉一个换行
    input.clear();
    input.seekg(0, std::ios::end);
    const std::streamoff size = static_cast<std::streamoff>(input.tellg());
    if (size > 0) {
        input.seekg(-1, std::ios::end);
        char last = '\0';
        if (input.get(last)) {
            trailing_newline_ = (last == '\n');
        }
    }

    if (lines_.empty()) {
        lines_.emplace_back();
    }
}

Buffer::Buffer(std::vector<std::string> lines, std::filesystem::path path) 
    : path_(std::move(path)),
      lines_(std::move(lines)),
      modified_(false),
      trailing_newline_(false) {
        if (lines_.empty()) {
            lines_.emplace_back();
        }
    }
    

std::size_t Buffer::GetLineCount() const {
    //返回文件行数
    return lines_.size();
}

const std::string& Buffer::GetLineAt(std::size_t row) const {
    //返回第row行的内容
    return lines_.at(row);
}


std::string Buffer::GetDisplayName() const {
    //返回文件名,若是新文件,返回"[No Name]"
    if(path_.empty()){
        return "[No Name]";
    }
    return path_.filename().string();
}

bool Buffer::IsModified() const {
    //返回文件和上次保存比起来是否被修改过
    return modified_;
}

void Buffer::InsertCharacter(std::size_t row, std::size_t column, char value) {
    //在第row行第col列插入一个value, 注意越界检查
    //column可以等于该行长度,表示插入到行末
    if (row >= lines_.size()) {
        throw std::out_of_range("InsertCharacter: row out of range");
    }
    if (column > lines_[row].size()) {
        throw std::out_of_range("InsertCharacter: column out of range");
    }

    lines_[row].insert(column, 1, value);
    modified_ = true;
}

void Buffer::EraseCharacter(std::size_t row, std::size_t column) {
    //在第row行第col列删除一个value, 被删除的位置必须真的存在字符
    if (row >= lines_.size()) {
        throw std::out_of_range("EraseCharacter: row out of range");
    }
    if (column >= lines_[row].size()) {
        throw std::out_of_range("EraseCharacter: column out of range");
    }

    lines_[row].erase(column, 1);
    modified_ = true;
}

void Buffer::SplitLine(std::size_t row, std::size_t column) {
    //在第row行第col列分割,即在此处敲了回车键
    if (row >= lines_.size()) {
        throw std::out_of_range("SplitLine: row out of range");
    }
    std::string& line = lines_[row];
    if (column > line.size()) {
        throw std::out_of_range("SplitLine: column out of range");
    }

    std::string tail = line.substr(column);
    line.resize(column);
    lines_.insert(lines_.begin() + static_cast<std::ptrdiff_t>(row + 1), std::move(tail));//转换成右值引用

    modified_ = true;
}

void Buffer::JoinLine(std::size_t row) {
    // 把第 row + 1 行合并进第 row 行
    if (lines_.size() < 2 || row + 1 >= lines_.size()) {
        throw std::out_of_range("JoinLine: row out of range");
    }

    lines_[row] += lines_[row + 1];
    lines_.erase(lines_.begin() + static_cast<std::ptrdiff_t>(row + 1));

    modified_ = true;
}

void Buffer::Save() {
    //把文件内容保存, 直接调用WriteTo方法
    if (path_.empty()) {
        throw std::runtime_error("No file name");
    }

    //写出的内容决定了下一次"没编辑就保存"时该不该补最后的换行
    const bool final_newline = modified_ || trailing_newline_;
    WriteTo(path_);
    trailing_newline_ = final_newline;
    modified_ = false;
}

void Buffer::SaveAs(const std::filesystem::path& path) {
    //写到新路径,成功后该缓冲区就对应这个新文件
    if (path.empty()) {
        throw std::runtime_error("No file name");
    }

    const bool final_newline = modified_ || trailing_newline_;
    WriteTo(path);
    trailing_newline_ = final_newline;
    path_ = path;
    modified_ = false;
}


void Buffer::WriteTo(const std::filesystem::path& path) const {
    //实际将缓冲区中的内容写入path指向的文件中
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output.is_open()) {
        throw std::runtime_error("Cannot write file: " + path.string());
    }

    for (std::size_t row = 0; row < lines_.size(); ++row) {
        output.write(lines_[row].data(), static_cast<std::streamsize>(lines_[row].size()));

        //行与行之间一定要有换行;最后一行之后是否补换行取决于是否真的编辑过,
        //以及原文件本来是否以换行结尾(没编辑过就要逐字节保持不变)
        const bool last_line = (row + 1 == lines_.size());
        if (!last_line || modified_ || trailing_newline_) {
            output.put('\n');
        }
    }

    if (!output) {
        throw std::runtime_error("Cannot write file: " + path.string());
    }
}

} // namespace sjtu
