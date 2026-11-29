#include "diagnostic_internal.h"

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace nopeui {
namespace diagnostic_detail {

constexpr std::size_t kMaximumArchiveEntryBytes = 512u * 1024u * 1024u;

void PutU16(std::string& out, unsigned value) {
    out.push_back(static_cast<char>(value & 0xFFu));
    out.push_back(static_cast<char>((value >> 8) & 0xFFu));
}

void PutU32(std::string& out, unsigned value) {
    for (int shift = 0; shift < 32; shift += 8) {
        out.push_back(static_cast<char>((value >> shift) & 0xFFu));
    }
}

void DosDateTime(unsigned& date, unsigned& time) {
    SYSTEMTIME now{};
    ::GetLocalTime(&now);
    date = ((static_cast<unsigned>(now.wYear) - 1980u) << 9) |
           (static_cast<unsigned>(now.wMonth) << 5) |
           static_cast<unsigned>(now.wDay);
    time = (static_cast<unsigned>(now.wHour) << 11) |
           (static_cast<unsigned>(now.wMinute) << 5) |
           (static_cast<unsigned>(now.wSecond) / 2u);
}

std::uint32_t Crc32(const unsigned char* data, std::size_t size) {
    static std::uint32_t table[256]{};
    static std::once_flag once;
    std::call_once(once, [] {
        for (std::uint32_t index = 0; index < 256; ++index) {
            std::uint32_t value = index;
            for (int bit = 0; bit < 8; ++bit) {
                value = (value & 1u) != 0 ? (0xEDB88320u ^ (value >> 1)) : (value >> 1);
            }
            table[index] = value;
        }
    });

    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t index = 0; index < size; ++index) {
        crc = table[(crc ^ data[index]) & 0xFFu] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

bool ReadFileBytes(const std::wstring& path, std::vector<unsigned char>& data) {
    const HANDLE file = ::CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    LARGE_INTEGER size{};
    if (!::GetFileSizeEx(file, &size) || size.QuadPart < 0 ||
        static_cast<std::size_t>(size.QuadPart) > kMaximumArchiveEntryBytes) {
        ::CloseHandle(file);
        return false;
    }

    data.resize(static_cast<std::size_t>(size.QuadPart));
    std::size_t offset = 0;
    while (offset < data.size()) {
        DWORD chunk = static_cast<DWORD>(std::min<std::size_t>(data.size() - offset, 1u << 20));
        DWORD read = 0;
        if (!::ReadFile(file, data.data() + offset, chunk, &read, nullptr) || read == 0) {
            ::CloseHandle(file);
            return false;
        }
        offset += read;
    }
    ::CloseHandle(file);
    return true;
}

bool CollectDiagnosticFiles(const std::wstring& directory, std::vector<ZipInput>& inputs) {
    WIN32_FIND_DATAW entry{};
    const std::wstring pattern = directory + L"\\*";
    const HANDLE find = ::FindFirstFileW(pattern.c_str(), &entry);
    if (find == INVALID_HANDLE_VALUE) {
        return false;
    }

    do {
        if ((entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            continue;
        }
        const std::wstring name = entry.cFileName;
        const bool log = name.starts_with(L"diagnostics") && name.ends_with(L".log");
        const bool dump = name.ends_with(L".dmp");
        if (!log && !dump) {
            continue;
        }

        ZipInput input;
        input.name = WideToUtf8(name);
        if (!ReadFileBytes(directory + L"\\" + name, input.data)) {
            continue;
        }
        inputs.push_back(std::move(input));
    } while (::FindNextFileW(find, &entry) != FALSE);

    ::FindClose(find);
    std::sort(
        inputs.begin(),
        inputs.end(),
        [](const ZipInput& left, const ZipInput& right) { return left.name < right.name; });
    return true;
}

bool WriteArchive(const std::wstring& path, const std::vector<ZipInput>& inputs) {
    struct CentralRecord {
        std::string name;
        std::uint32_t crc = 0;
        std::uint32_t size = 0;
        std::uint32_t offset = 0;
    };

    unsigned dos_date = 0;
    unsigned dos_time = 0;
    DosDateTime(dos_date, dos_time);

    std::string archive;
    std::vector<CentralRecord> central;
    central.reserve(inputs.size());

    for (const ZipInput& input : inputs) {
        CentralRecord record;
        record.name = input.name;
        record.crc = Crc32(input.data.data(), input.data.size());
        record.size = static_cast<std::uint32_t>(input.data.size());
        record.offset = static_cast<std::uint32_t>(archive.size());
        central.push_back(record);

        PutU32(archive, 0x04034b50u);
        PutU16(archive, 20);
        PutU16(archive, 0x0800u);
        PutU16(archive, 0);
        PutU16(archive, dos_time);
        PutU16(archive, dos_date);
        PutU32(archive, record.crc);
        PutU32(archive, record.size);
        PutU32(archive, record.size);
        PutU16(archive, static_cast<unsigned>(input.name.size()));
        PutU16(archive, 0);
        archive.append(input.name);
        if (!input.data.empty()) {
            archive.append(
                reinterpret_cast<const char*>(input.data.data()), input.data.size());
        }
    }

    const std::uint32_t central_offset = static_cast<std::uint32_t>(archive.size());
    for (const CentralRecord& record : central) {
        PutU32(archive, 0x02014b50u);
        PutU16(archive, 20);
        PutU16(archive, 20);
        PutU16(archive, 0x0800u);
        PutU16(archive, 0);
        PutU16(archive, dos_time);
        PutU16(archive, dos_date);
        PutU32(archive, record.crc);
        PutU32(archive, record.size);
        PutU32(archive, record.size);
        PutU16(archive, static_cast<unsigned>(record.name.size()));
        PutU16(archive, 0);
        PutU16(archive, 0);
        PutU16(archive, 0);
        PutU16(archive, 0);
        PutU32(archive, 0);
        PutU32(archive, record.offset);
        archive.append(record.name);
    }

    const std::uint32_t central_size =
        static_cast<std::uint32_t>(archive.size()) - central_offset;
    PutU32(archive, 0x06054b50u);
    PutU16(archive, 0);
    PutU16(archive, 0);
    PutU16(archive, static_cast<unsigned>(central.size()));
    PutU16(archive, static_cast<unsigned>(central.size()));
    PutU32(archive, central_size);
    PutU32(archive, central_offset);
    PutU16(archive, 0);

    const HANDLE file = ::CreateFileW(
        path.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    const BOOL result = ::WriteFile(
        file,
        archive.data(),
        static_cast<DWORD>(archive.size()),
        &written,
        nullptr);
    ::CloseHandle(file);
    return result != FALSE && written == archive.size();
}

}  // namespace diagnostic_detail
}  // namespace nopeui
