#include "users/NativeFileSystem.hpp"

#include <chrono>
#include <random>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace tecflix::users {
namespace {

#ifdef _WIN32
HANDLE nativeHandle(FileHandle handle) {
    return reinterpret_cast<HANDLE>(handle);
}

FileHandle abstractHandle(HANDLE handle) {
    return reinterpret_cast<FileHandle>(handle);
}

std::system_error windowsError(const char* operation) {
    return std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                             operation);
}
#else
int nativeHandle(FileHandle handle) { return static_cast<int>(handle); }
FileHandle abstractHandle(int handle) { return static_cast<FileHandle>(handle); }

std::system_error posixError(const char* operation) {
    return std::system_error(errno, std::generic_category(), operation);
}
#endif

}  // namespace

void NativeFileSystem::createDirectories(const std::filesystem::path& path) {
    std::error_code error;
    std::filesystem::create_directories(path, error);
    if (error) throw std::system_error(error, "create_directories");
}

FileHandle NativeFileSystem::open(const std::filesystem::path& path, OpenMode mode) {
#ifdef _WIN32
    DWORD access = GENERIC_READ;
    DWORD creation = OPEN_EXISTING;
    if (mode != OpenMode::ReadOnly) access |= GENERIC_WRITE;
    if (mode == OpenMode::CreateOrOpen) creation = OPEN_ALWAYS;
    if (mode == OpenMode::CreateTruncate) creation = CREATE_ALWAYS;
    HANDLE handle = CreateFileW(path.c_str(), access, FILE_SHARE_READ, nullptr, creation,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) throw windowsError("CreateFileW");
    return abstractHandle(handle);
#else
    int flags = O_CLOEXEC;
    switch (mode) {
        case OpenMode::ReadOnly: flags |= O_RDONLY; break;
        case OpenMode::ReadWrite: flags |= O_RDWR; break;
        case OpenMode::CreateOrOpen: flags |= O_RDWR | O_CREAT; break;
        case OpenMode::CreateTruncate: flags |= O_RDWR | O_CREAT | O_TRUNC; break;
    }
    const int fd = ::open(path.c_str(), flags, 0600);
    if (fd < 0) throw posixError("open");
    return abstractHandle(fd);
#endif
}

void NativeFileSystem::close(FileHandle handle) noexcept {
    if (handle == kInvalidFileHandle) return;
#ifdef _WIN32
    CloseHandle(nativeHandle(handle));
#else
    ::close(nativeHandle(handle));
#endif
}

std::uint64_t NativeFileSystem::size(FileHandle handle) {
    std::lock_guard<std::mutex> lock(ioMutex_);
#ifdef _WIN32
    LARGE_INTEGER value{};
    if (!GetFileSizeEx(nativeHandle(handle), &value)) throw windowsError("GetFileSizeEx");
    return static_cast<std::uint64_t>(value.QuadPart);
#else
    struct stat info {};
    if (::fstat(nativeHandle(handle), &info) != 0) throw posixError("fstat");
    return static_cast<std::uint64_t>(info.st_size);
#endif
}

std::size_t NativeFileSystem::readAt(FileHandle handle, std::uint64_t offset,
                                     std::uint8_t* destination, std::size_t length) {
    std::lock_guard<std::mutex> lock(ioMutex_);
#ifdef _WIN32
    LARGE_INTEGER position{};
    position.QuadPart = static_cast<LONGLONG>(offset);
    if (!SetFilePointerEx(nativeHandle(handle), position, nullptr, FILE_BEGIN))
        throw windowsError("SetFilePointerEx");
    DWORD transferred = 0;
    const DWORD requested = static_cast<DWORD>(length > MAXDWORD ? MAXDWORD : length);
    if (!ReadFile(nativeHandle(handle), destination, requested, &transferred, nullptr))
        throw windowsError("ReadFile");
    return static_cast<std::size_t>(transferred);
#else
    const auto count = ::pread(nativeHandle(handle), destination, length,
                               static_cast<off_t>(offset));
    if (count < 0) throw posixError("pread");
    return static_cast<std::size_t>(count);
#endif
}

std::size_t NativeFileSystem::append(FileHandle handle, const std::uint8_t* data,
                                    std::size_t length) {
    std::lock_guard<std::mutex> lock(ioMutex_);
#ifdef _WIN32
    LARGE_INTEGER end{};
    if (!SetFilePointerEx(nativeHandle(handle), end, nullptr, FILE_END))
        throw windowsError("SetFilePointerEx");
    DWORD transferred = 0;
    const DWORD requested = static_cast<DWORD>(length > MAXDWORD ? MAXDWORD : length);
    if (!WriteFile(nativeHandle(handle), data, requested, &transferred, nullptr))
        throw windowsError("WriteFile");
    return static_cast<std::size_t>(transferred);
#else
    // DataLog uses one serialized writer per locked data directory. Seek and
    // write while holding ioMutex_ so a reopened descriptor appends after the
    // validated prefix. Do not set O_APPEND on the handle: writeAt/pwrite is
    // used by the B-tree and must preserve its requested page offset.
    if (::lseek(nativeHandle(handle), 0, SEEK_END) < 0) throw posixError("lseek(append)");
    const auto count = ::write(nativeHandle(handle), data, length);
    if (count < 0) throw posixError("write");
    return static_cast<std::size_t>(count);
#endif
}

std::size_t NativeFileSystem::writeAt(FileHandle handle, std::uint64_t offset,
                                      const std::uint8_t* data, std::size_t length) {
    std::lock_guard<std::mutex> lock(ioMutex_);
#ifdef _WIN32
    LARGE_INTEGER position{};
    position.QuadPart = static_cast<LONGLONG>(offset);
    if (!SetFilePointerEx(nativeHandle(handle), position, nullptr, FILE_BEGIN))
        throw windowsError("SetFilePointerEx");
    DWORD transferred = 0;
    const DWORD requested = static_cast<DWORD>(length > MAXDWORD ? MAXDWORD : length);
    if (!WriteFile(nativeHandle(handle), data, requested, &transferred, nullptr))
        throw windowsError("WriteFile");
    return static_cast<std::size_t>(transferred);
#else
    const auto count = ::pwrite(nativeHandle(handle), data, length,
                                static_cast<off_t>(offset));
    if (count < 0) throw posixError("pwrite");
    return static_cast<std::size_t>(count);
#endif
}

void NativeFileSystem::truncate(FileHandle handle, std::uint64_t length) {
    std::lock_guard<std::mutex> lock(ioMutex_);
#ifdef _WIN32
    LARGE_INTEGER position{};
    position.QuadPart = static_cast<LONGLONG>(length);
    if (!SetFilePointerEx(nativeHandle(handle), position, nullptr, FILE_BEGIN) ||
        !SetEndOfFile(nativeHandle(handle)))
        throw windowsError("SetEndOfFile");
#else
    if (::ftruncate(nativeHandle(handle), static_cast<off_t>(length)) != 0)
        throw posixError("ftruncate");
#endif
}

void NativeFileSystem::sync(FileHandle handle) {
    std::lock_guard<std::mutex> lock(ioMutex_);
#ifdef _WIN32
    if (!FlushFileBuffers(nativeHandle(handle))) throw windowsError("FlushFileBuffers");
#else
    if (::fsync(nativeHandle(handle)) != 0) throw posixError("fsync");
#endif
}

FileHandle NativeFileSystem::lockExclusive(const std::filesystem::path& path) {
#ifdef _WIN32
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) throw windowsError("CreateFileW(lock)");
    OVERLAPPED overlapped{};
    if (!LockFileEx(handle, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0,
                    MAXDWORD, MAXDWORD, &overlapped)) {
        const auto error = windowsError("LockFileEx");
        CloseHandle(handle);
        throw error;
    }
    return abstractHandle(handle);
#else
    const int fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (fd < 0) throw posixError("open(lock)");
    if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
        const auto error = posixError("flock");
        ::close(fd);
        throw error;
    }
    return abstractHandle(fd);
#endif
}

void NativeFileSystem::atomicReplace(const std::filesystem::path& source,
                                     const std::filesystem::path& destination) {
#ifdef _WIN32
    if (!MoveFileExW(source.c_str(), destination.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw windowsError("MoveFileExW");
#else
    if (::rename(source.c_str(), destination.c_str()) != 0) throw posixError("rename");
    syncDirectory(destination.parent_path());
#endif
}

void NativeFileSystem::remove(const std::filesystem::path& path) {
    std::error_code error;
    std::filesystem::remove(path, error);
    if (error) throw std::system_error(error, "remove");
}

void NativeFileSystem::syncDirectory(const std::filesystem::path& directory) {
#ifdef _WIN32
    (void)directory;
#else
    const auto path = directory.empty() ? std::filesystem::path(".") : directory;
    const int fd = ::open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) throw posixError("open(directory)");
    const int result = ::fsync(fd);
    const int savedError = errno;
    ::close(fd);
    if (result != 0) {
        errno = savedError;
        throw posixError("fsync(directory)");
    }
#endif
}

std::int64_t SystemClock::unixSeconds() const {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

UserId RandomIdGenerator::generate() {
    std::random_device source;
    UserId result;
    for (auto& byte : result.bytes) byte = static_cast<std::uint8_t>(source());
    return result;
}

}  // namespace tecflix::users
