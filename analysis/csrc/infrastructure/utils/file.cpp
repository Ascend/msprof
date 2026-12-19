/*
 * -------------------------------------------------------------------------
 * This file is part of the MindStudio project.
 * Copyright (c) 2025 Huawei Technologies Co.,Ltd.
 *
 * MindStudio is licensed under Mulan PSL v2.
 * You can use this software according to the terms and conditions of the Mulan PSL v2.
 * You may obtain a copy of Mulan PSL v2 at:
 *
 *          http://license.coscl.org.cn/MulanPSL2
 *
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
 * See the Mulan PSL v2 for more details.
 * -------------------------------------------------------------------------
 */

#include "analysis/csrc/infrastructure/utils/file.h"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <set>
#include <unordered_map>

#include "analysis/csrc/infrastructure/dfx/error_code.h"
#include "analysis/csrc/infrastructure/dfx/log.h"
#include "analysis/csrc/infrastructure/utils/utils.h"

namespace Analysis
{
namespace Utils
{

namespace
{
const uint16_t MAX_PATH_SIZE = 4096;
const uint32_t MAX_SUB_FILES_SIZE = 100000;
const uint64_t MAX_JSON_FILE_READ_SIZE = UINT64_MAX;  // 18.45 EB
constexpr int DIR_CHECK_MODE = R_OK | W_OK | X_OK;    // rwx
const int MAX_DEPTH = 20;
const std::unordered_map<std::string, std::string> INVALID_CHAR = {
    {"\n", "\\n"},         {"\f", "\\f"},  {"\r", "\\r"}, {"\b", "\\b"},  {"\t", "\\t"}, {"\v", "\\v"},
    {"\u007F", "\\u007F"}, {"\"", "\\\""}, {"'", "\'"},   {"\\", "\\\\"}, {"%", "\\%"},  {">", "\\>"},
    {"<", "\\<"},          {"|", "\\|"},   {"&", "\\&"},  {"$", "\\$"}};

bool CheckFilePath(const std::string &path)
{
    if (path.empty() || path.size() > MAX_PATH_SIZE)
    {
        ERROR("Invalid file path length: %.", path.size());
        return false;
    }
    if (path.find('\0') != std::string::npos)
    {
        ERROR("The file path contains an embedded null character.");
        return false;
    }
    for (const auto &item : INVALID_CHAR)
    {
        if (path.find(item.first) != std::string::npos)
        {
            ERROR("The file path contains invalid character: %.", item.second);
            return false;
        }
    }
    return true;
}

struct TemporaryFile
{
    std::string path;
    int descriptor = -1;
    bool created = false;
    ~TemporaryFile()
    {
        if (descriptor >= 0 && close(descriptor) != 0)
        {
            ERROR("Close temporary file failed: %, reason: %.", path, strerror(errno));
        }
        if (created && !File::DeleteFile(path))
        {
            ERROR("Remove temporary file failed: %, reason: %.", path, strerror(errno));
        }
    }
};
}  // namespace

bool File::GetMetadata(const std::string &filePath, FileMetadata &metadata)
{
    metadata = {};
    if (!CheckFilePath(filePath))
    {
        return false;
    }
    struct stat info
    {
    };
    if (stat(filePath.c_str(), &info) != 0)
    {
        ERROR("Read file metadata failed: %, reason: %.", filePath, strerror(errno));
        return false;
    }
    if (!S_ISREG(info.st_mode))
    {
        ERROR("Cannot read regular file metadata: % is not a regular file.", filePath);
        return false;
    }
    metadata.size = info.st_size;
    metadata.modifiedTime = info.st_mtime;
    metadata.modifiedTimeNanoseconds = info.st_mtim.tv_nsec;
    return true;
}

bool File::WriteTextAtomic(const std::string &filePath, const std::string &content, const mode_t &permission)
{
    if (!CheckFilePath(filePath))
    {
        return false;
    }
    const auto parent = filePath.find_last_of("/\\") == std::string::npos ? "." : ParentPath(filePath);
    if (!CheckDir(parent))
    {
        return false;
    }
    struct stat target
    {
    };
    if (lstat(filePath.c_str(), &target) == 0)
    {
        if (!S_ISREG(target.st_mode))
        {
            ERROR("Cannot atomically replace a non-regular file: %.", filePath);
            return false;
        }
    }
    else if (errno != ENOENT)
    {
        ERROR("Check atomic write target failed: %, reason: %.", filePath, strerror(errno));
        return false;
    }
    if (!FileWriter::Check(filePath))
    {
        return false;
    }
    TemporaryFile temporary;
    temporary.path = filePath + ".tmp.XXXXXX";
    std::vector<char> name(temporary.path.begin(), temporary.path.end());
    name.push_back('\0');
    temporary.descriptor = mkstemp(name.data());
    if (temporary.descriptor < 0)
    {
        ERROR("Create atomic write temporary file failed for %, reason: %.", filePath, strerror(errno));
        return false;
    }
    std::copy(name.begin(), name.end() - 1, temporary.path.begin());
    temporary.created = true;
    // Keep the exclusively created descriptor open; reopening the path could follow a substituted symbolic link.
    if (fchmod(temporary.descriptor, permission) != 0)
    {
        ERROR("Set temporary file permissions failed: %, reason: %.", temporary.path, strerror(errno));
        return false;
    }
    size_t written = 0;
    while (written < content.size())
    {
        const auto count = write(temporary.descriptor, content.data() + written, content.size() - written);
        if (count < 0 && errno == EINTR)
        {
            continue;
        }
        if (count <= 0)
        {
            ERROR("Write atomic temporary file failed: %, bytes written: %, reason: %.", temporary.path, written,
                  count < 0 ? strerror(errno) : "zero bytes written");
            return false;
        }
        written += count;
    }
    const int descriptor = temporary.descriptor;
    temporary.descriptor = -1;
    if (close(descriptor) != 0)
    {
        ERROR("Close atomic temporary file failed: %, reason: %.", temporary.path, strerror(errno));
        return false;
    }
    if (rename(temporary.path.c_str(), filePath.c_str()) != 0)
    {
        ERROR("Publish atomic file failed, source: %, target: %, reason: %.", temporary.path, filePath,
              strerror(errno));
        return false;
    }
    temporary.created = false;
    return true;
}

bool File::Chmod(const std::string &path, const mode_t &mode)
{
    if (path.empty())
    {
        ERROR("The file path is empty.");
        return false;
    }
    return chmod(path.c_str(), mode) == 0;
}

bool File::Access(const std::string &path, const int &mode)
{
    if (path.empty())
    {
        ERROR("The file path is empty.");
        return false;
    }
    return access(path.c_str(), mode) == 0;
}

bool File::DeleteFile(const std::string &filePath)
{
    if (filePath.empty())
    {
        ERROR("The file path is empty.");
        return false;
    }
    return unlink(filePath.c_str()) == 0;
}

bool File::Exist(const std::string &path) { return Access(path, F_OK); }

bool File::IsSoftLink(const std::string &path)
{
    if (path.empty())
    {
        ERROR("The file path is empty.");
        return false;
    }
    std::string tmpPath = Rstrip(path, "./");
    struct stat fileStat;
    if (lstat(tmpPath.c_str(), &fileStat) != 0)
    {
        ERROR("The file lstat failed. The Error code is %", strerror(errno));
        return false;
    }
    return S_ISLNK(fileStat.st_mode);
}

bool File::IsFile(const std::string &path)
{
    if (path.empty())
    {
        ERROR("The file path is empty.");
        return false;
    }
    struct stat fileStat;
    if (stat(path.c_str(), &fileStat) != 0)
    {
        ERROR("The file stat failed.");
        return false;
    }
    return fileStat.st_mode & S_IFREG;
}

uint64_t File::Size(const std::string &filePath)
{
    if (filePath.empty())
    {
        ERROR("The file path is empty.");
        return 0;
    }
    struct stat fileStat;
    if (lstat(filePath.c_str(), &fileStat) != 0)
    {
        ERROR("The file lstat failed. The Error code is %", strerror(errno));
        return 0;
    }
    return fileStat.st_size;
}

bool File::CheckDir(const std::string &path, bool logIfMissing)
{
    if (path.empty())
    {
        ERROR("The directory path is empty.");
        return false;
    }
    if (path.size() > MAX_PATH_SIZE)
    {
        ERROR("The length of path '%' > %.", path, MAX_PATH_SIZE);
        return false;
    }
    for (auto &item : INVALID_CHAR)
    {
        if (path.find(item.first) != std::string::npos)
        {
            ERROR("The path contains invalid character: %.", item.second.c_str());
            return false;
        }
    }
    if (!File::Exist(path))
    {
        if (logIfMissing)
        {
            ERROR("The directory path '%' not exists.", path);
        }
        return false;
    }
    if (IsSoftLink(path))
    {
        WARN("The path '%' is soft link.", path);
    }
    if (!File::Access(path, DIR_CHECK_MODE))
    {
        ERROR("The path '%' have no rwx access.", path);
        return false;
    }
    return true;
}

bool File::IsDirNotEmpty(const std::string &path)
{
    DIR *dir = opendir(path.c_str());
    if (dir == nullptr)
    {
        return false;
    }
    dirent *entry;
    while ((entry = readdir(dir)) != nullptr)
    {
        const std::string entryName(entry->d_name);
        if (entryName != "." && entryName != "..")
        {
            closedir(dir);
            return true;
        }
    }
    closedir(dir);
    return false;
}

bool File::CreateDir(const std::string &path, const mode_t &mode)
{
    if (path.empty())
    {
        ERROR("Create directory path is empty.");
        return false;
    }
    if (File::Exist(path))
    {
        if (IsSoftLink(path))
        {
            WARN("The path '%' is soft link.", path);
        }
        if (!File::Access(path, DIR_CHECK_MODE))
        {
            ERROR("The path '%' have no rwx access.", path);
            return false;
        }
        return true;
    }
    if (mkdir(path.c_str(), mode) != 0)
    {
        ERROR("Create directory '%' failed.", path);
        return false;
    }
    return true;
}

bool File::RemoveDir(const std::string &path, int depth)
{
    if (depth >= MAX_DEPTH)
    {
        ERROR("The maximum recursion depth is exceeded");
        return false;
    }
    if (!File::Check(path))
    {
        ERROR("Remove dir failed, check path error.");
        return false;
    }
    DIR *dir = opendir(path.c_str());  // 打开目录
    if (dir == nullptr)
    {  // 打开目录失败
        ERROR("Remove dir failed, open dir error.");
        return false;
    }
    const struct dirent *entry = nullptr;
    while ((entry = readdir(dir)) != nullptr)
    {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
        {  // 跳过当前目录和父目录
            continue;
        }
        auto absPath = path + "/" + entry->d_name;
        struct stat st;
        if (lstat(absPath.c_str(), &st) == -1)
        {  // 获取文件/文件夹的属性
            closedir(dir);
            ERROR("Remove dir failed, lstat error.");
            return false;
        }
        if (S_ISDIR(st.st_mode))
        {  // 如果是文件夹，递归删除
            if (!RemoveDir(absPath, depth + 1))
            {
                closedir(dir);
                ERROR("Remove dir failed, rm child dir error.");
                return false;
            }
            rmdir(absPath.c_str());  // 删除文件夹
        }
        else
        {  // 如果是文件，直接删除
            remove(absPath.c_str());
        }
    }
    // 关闭目录流
    closedir(dir);
    // 删除当前目录
    if (rmdir(path.c_str()) != 0)
    {
        ERROR("Remove dir failed.");
        return false;
    }
    return true;
}

std::string File::PathJoin(const std::vector<std::string> &paths)
{
    if (paths.empty())
    {
        ERROR("The file stat failed.");
        return "";
    }
    std::stringstream ss;
    for (size_t i = 0; i < paths.size(); ++i)
    {
        if (i == 0)
        {
            ss << paths[i];
            continue;
        }
        ss << "/" << paths[i];
    }
    return ss.str();
}

std::vector<std::string> File::GetFilesWithPrefix(const std::string &path, const std::string &prefix)
{
    std::vector<std::string> res;
    DIR *dir = opendir(path.c_str());
    if (dir == nullptr)
    {
        ERROR("Failed open directory: '%'", path);
        return res;
    }
    dirent *entry;
    while ((entry = readdir(dir)) != nullptr)
    {
        std::string fileName(entry->d_name);
        if (fileName.size() < prefix.size())
        {
            continue;
        }
        if (fileName.substr(0, prefix.size()) == prefix)
        {  // 如果fileName是以prefix为前缀
            if (res.size() > MAX_SUB_FILES_SIZE)
            {
                closedir(dir);
                WARN("Find more than % sub files in '%' dir", MAX_SUB_FILES_SIZE, path);
                return res;
            }
            std::vector<std::string> paths;
            paths.emplace_back(path);
            paths.emplace_back(fileName);
            res.emplace_back(PathJoin(paths));
        }
    }
    closedir(dir);
    return res;
}

std::vector<std::string> File::FilterFileWithSuffix(const std::vector<std::string> &files, const std::string &suffix)
{
    if (suffix.empty())
    {
        return files;
    }
    std::vector<std::string> res;
    for (const auto &file : files)
    {
        // 过滤掉以suffix为后缀的file
        if (file.size() >= suffix.size() && file.substr(file.size() - suffix.size(), file.size()) == suffix)
        {
            continue;
        }
        res.emplace_back(file);
    }
    return res;
}

bool File::Check(const std::string &path, uint64_t maxReadFileBytes)
{
    if (path.empty())
    {
        ERROR("The file path is empty.");
        return false;
    }
    if (path.size() > MAX_PATH_SIZE)
    {
        ERROR("The length of file path '%' > %.", path, MAX_PATH_SIZE);
        return false;
    }
    if (IsSoftLink(path))
    {
        WARN("The path '%' is soft link.", path);
    }
    if (File::Size(path) > maxReadFileBytes)
    {
        ERROR("The file '%' size > %.", path, maxReadFileBytes);
        return false;
    }
    return true;
}

void FileReader::Open(const std::string &path, const std::ios_base::openmode &mode)
{
    if (!Check(path))
    {
        ERROR("The FileReader open check failed: '%'.", path);
        return;
    }
    if (IsOpen())
    {
        ERROR("The FileReader is opened: '%'.", path);
        return;
    }
    inStream_.open(path, mode);
    if (inStream_.fail())
    {
        ERROR("Open file '%' failed", path);
        return;
    }
    path_ = path;
}

int FileReader::ReadBinary(std::stringstream &ss)
{
    if (!IsOpen())
    {
        ERROR("File '%' not open.", path_);
        return ANALYSIS_ERROR;
    }
    inStream_.clear();
    inStream_.seekg(0, std::ios::beg);
    if (inStream_.fail())
    {
        ERROR("Seek file '%' failed.", path_);
        return ANALYSIS_ERROR;
    }
    std::array<char, 4096> buffer{};
    while (inStream_)
    {
        inStream_.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        const auto count = inStream_.gcount();
        if (count > 0)
        {
            ss.write(buffer.data(), count);
            if (ss.fail())
            {
                ERROR("Read binary file '%' failed.", path_);
                return ANALYSIS_ERROR;
            }
        }
    }
    if (inStream_.bad() || (!inStream_.eof() && inStream_.fail()) || ss.fail())
    {
        ERROR("Read binary file '%' failed.", path_);
        return ANALYSIS_ERROR;
    }
    return ANALYSIS_OK;
}

bool FileReader::Seek(uint64_t offset)
{
    if (!IsOpen())
    {
        ERROR("File '%' not open.", path_);
        return false;
    }
    if (offset > static_cast<uint64_t>(std::numeric_limits<std::streamoff>::max()))
    {
        ERROR("Seek offset % exceeds streamoff max for file '%'.", offset, path_);
        return false;
    }
    inStream_.clear();
    inStream_.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    if (inStream_.fail())
    {
        ERROR("Seek file '%' failed.", path_);
        return false;
    }
    return true;
}

bool FileReader::ReadBytes(uint8_t *buffer, size_t size, size_t &bytesRead)
{
    bytesRead = 0;
    if (!IsOpen())
    {
        ERROR("File '%' not open.", path_);
        return false;
    }
    if (size == 0)
    {
        return true;
    }
    if (buffer == nullptr)
    {
        ERROR("Read buffer is null for file '%'.", path_);
        return false;
    }
    const size_t maxChunk = static_cast<size_t>(std::numeric_limits<std::streamsize>::max());
    size_t totalRead = 0;
    while (totalRead < size)
    {
        const size_t chunk = std::min(size - totalRead, maxChunk);
        inStream_.read(reinterpret_cast<char *>(buffer + totalRead), static_cast<std::streamsize>(chunk));
        const std::streamsize count = inStream_.gcount();
        if (count > 0)
        {
            totalRead += static_cast<size_t>(count);
        }
        if (inStream_.bad())
        {
            ERROR("Read binary file '%' failed.", path_);
            bytesRead = totalRead;
            return false;
        }
        if (count == 0 || inStream_.eof() || inStream_.fail())
        {
            break;
        }
    }
    if (!inStream_.eof() && inStream_.fail())
    {
        ERROR("Read binary file '%' failed.", path_);
        bytesRead = totalRead;
        return false;
    }
    bytesRead = totalRead;
    return true;
}

int FileReader::ReadText(std::vector<std::string> &text)
{
    if (!IsOpen())
    {
        ERROR("File '%' not open.", path_);
        return ANALYSIS_ERROR;
    }
    std::string line;
    while (getline(inStream_, line))
    {
        text.emplace_back(line);
    }
    return ANALYSIS_OK;
}

int FileReader::ReadJson(nlohmann::json &content)
{
    if (!IsOpen())
    {
        ERROR("File '%' not open.", path_);
        return ANALYSIS_ERROR;
    }
    try
    {
        content = nlohmann::json::parse(inStream_);
    }
    catch (const nlohmann::json::parse_error &e)
    {
        ERROR("Read json failed: '%'", path_);
        ERROR("%", e.what());
        return ANALYSIS_ERROR;
    }
    return ANALYSIS_OK;
}

bool FileReader::Check(const std::string &path, uint64_t maxReadFileBytes)
{
    if (!File::Check(path, maxReadFileBytes))
    {
        ERROR("The FileReader check failed: '%'.", path);
        return false;
    }
    if (!File::IsFile(path))
    {
        ERROR("The read path '%' is not a file.", path);
        return false;
    }
    if (!File::Access(path, R_OK))
    {
        ERROR("The file '%' has no read permission.", path);
        return false;
    }
    return true;
}

bool FileReader::IsOpen() const { return inStream_.is_open(); }

void FileReader::Close()
{
    if (IsOpen())
    {
        inStream_.close();
    }
}

bool FileWriter::Check(const std::string &path, uint64_t maxReadFileBytes)
{
    if (!File::Exist(path))
    {
        INFO("The file not exists: %.", path);
        return true;
    }
    if (!File::Check(path, maxReadFileBytes))
    {
        ERROR("The FileWriter check failed: '%'.", path);
        return false;
    }
    if (!File::IsFile(path))
    {
        ERROR("The write path '%' is not a file.", path);
        return false;
    }
    if (!File::Access(path, W_OK))
    {
        ERROR("The file '%' has no write permission.", path);
        return false;
    }
    return true;
}

void FileWriter::Open(const std::string &path, const std::ios_base::openmode &mode)
{
    if (!Check(path, MAX_JSON_FILE_READ_SIZE))
    {
        ERROR("The FileWriter open check failed: '%'.", path);
        return;
    }
    if (IsOpen())
    {
        ERROR("The FileReader is opened: '%'.", path);
        return;
    }
    outStream_.open(path, mode);
    if (outStream_.fail())
    {
        ERROR("Open '%' failed", path);
        return;
    }
    File::Chmod(path, permission_);
    path_ = path;
}

void FileWriter::WriteText(const std::string &content)
{
    if (IsOpen())
    {
        outStream_ << content;
        outStream_.flush();
    }
}

void FileWriter::WriteText(const char *content, std::size_t len)
{
    if (IsOpen())
    {
        outStream_.write(content, len);
        outStream_.flush();
    }
}

void FileWriter::WriteTextBack(const std::string &content, int back)
{
    if (IsOpen())
    {
        if (content.size() < static_cast<std::size_t>(std::abs(back)))
        {
            ERROR("The length of the overwritten content exceeds the length of the written content.");
            return;
        }
        outStream_.seekp(back, std::ios_base::end);
        if (outStream_.fail())
        {
            ERROR("The offset is over file's range");
            return;
        }
        outStream_ << content;
        outStream_.flush();
    }
}

bool FileWriter::IsOpen() const { return outStream_.is_open(); }

void FileWriter::Close()
{
    if (IsOpen())
    {
        outStream_.close();
    }
}

std::vector<std::string> File::GetOriginData(const std::string &path, const std::vector<std::string> &prePatterns,
                                             const std::vector<std::string> &sufFilters)
{
    std::vector<std::string> files;
    for (const auto &prefix : prePatterns)
    {
        auto matchedFiles = File::GetFilesWithPrefix(path, prefix);
        for (const auto &filter : sufFilters)
        {
            matchedFiles = File::FilterFileWithSuffix(matchedFiles, filter);
        }

        std::move(matchedFiles.begin(), matchedFiles.end(), back_inserter(files));
    }
    return files;
}
std::vector<std::string> File::SortFilesByAgingAndSliceNum(std::vector<std::string> &files)
{
    static std::set<std::string> usefulPre = {"aging", "unaging"};
    auto func = [](std::string &f1, std::string &f2)
    {
        auto base1 = BaseName(f1);
        auto base2 = BaseName(f2);
        if (base1.empty() or base2.empty())
        {
            ERROR("Illegal file name % or %", base1, base2);
            return base1 > base2;
        }
        uint32_t sliceNum1;
        uint32_t sliceNum2;
        auto patternAging1 = Split(base1, ".");
        auto patternAging2 = Split(base2, ".");
        auto patternSlice1 = Split(base1, "_");
        auto patternSlice2 = Split(base2, "_");
        if (usefulPre.find(patternAging1[0]) == usefulPre.end() or usefulPre.find(patternAging2[0]) == usefulPre.end())
        {
            ERROR("Illegal file name % or %, aging|unaging prefix is needed", base1, base2);
            return base1 > base2;
        }
        if (!IsNumber(patternSlice1.back()) or !IsNumber(patternSlice2.back()))
        {
            ERROR("Illegal file name % or %, no slice num found", base1, base2);
            return base1 > base2;
        }
        StrToU32(sliceNum1, patternSlice1.back());
        StrToU32(sliceNum2, patternSlice2.back());
        // 为了配合compact解析 优先级unaging>aging
        return patternAging1[0] > patternAging2[0] or (patternAging1[0] == patternAging2[0] and sliceNum1 < sliceNum2);
    };
    std::sort(files.begin(), files.end(), func);
    return files;
}
std::string File::BaseName(const std::string &path)
{
    if (path.empty())
    {
        return path;
    }
    return Split(path, "/").back();
}

std::string File::ParentPath(const std::string &path)
{
    const std::size_t pos = path.find_last_of("/\\");
    if (pos == std::string::npos)
    {
        return path;
    }
    if (pos == 0)
    {
        return path.substr(0, 1);
    }
    return path.substr(0, pos);
}

uint64_t File::GetSliceNum(const std::string &path)
{
    const std::string baseName = BaseName(path);
    std::string::size_type end = baseName.size();
    while (end > 0 && std::isdigit(static_cast<unsigned char>(baseName[end - 1])) == 0)
    {
        --end;
    }
    std::string::size_type begin = end;
    while (begin > 0 && std::isdigit(static_cast<unsigned char>(baseName[begin - 1])) != 0)
    {
        --begin;
    }
    if (begin == end)
    {
        return 0;
    }
    uint64_t sliceNum = 0;
    if (StrToU64(sliceNum, baseName.substr(begin, end - begin)) != ANALYSIS_OK)
    {
        return 0;
    }
    return sliceNum;
}

std::vector<std::string> File::GetOriginDataBySliceNum(const std::string &path,
                                                       const std::vector<std::string> &prePatterns,
                                                       const std::vector<std::string> &sufFilters)
{
    auto files = GetOriginData(path, prePatterns, sufFilters);
    std::sort(files.begin(), files.end(),
              [](const std::string &lhs, const std::string &rhs)
              {
                  const auto lhsSlice = GetSliceNum(lhs);
                  const auto rhsSlice = GetSliceNum(rhs);
                  if (lhsSlice != rhsSlice)
                  {
                      return lhsSlice < rhsSlice;
                  }
                  return BaseName(lhs) < BaseName(rhs);
              });
    return files;
}

}  // namespace Utils
}  // namespace Analysis
