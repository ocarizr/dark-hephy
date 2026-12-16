#pragma once

namespace dh::artifacts
{
enum class DirectoryTransfer
{
    Copy,
    Move,
};

struct ArchivePublication
{
    DirectoryTransfer transfer = DirectoryTransfer::Copy;
    bool latest = false;
    bool operator==(const ArchivePublication &) const = default;
};
} // namespace dh::artifacts
