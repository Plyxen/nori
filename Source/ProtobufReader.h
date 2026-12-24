#pragma once

#include <cstdint>
#include <string>
#include <vector>

class ProtobufReader {
public:
    ProtobufReader(const std::uint8_t* data, int size) : data{ data }, size{ size } {}

    [[nodiscard]] std::int32_t readInt32(std::uint32_t index) const noexcept
    {
        std::int32_t result = -1;
        forEachField([&](std::uint32_t field, std::uint32_t type, std::uint64_t value, int) {
            if (field != index || type != Varint)
                return true;
            result = static_cast<std::int32_t>(value);
            return false;
        });
        return result;
    }

    [[nodiscard]] std::vector<std::string> readRepeatedString(std::uint32_t index) const noexcept
    {
        std::vector<std::string> strings;
        forEachField([&](std::uint32_t field, std::uint32_t type, std::uint64_t value, int offset) {
            if (field == index && type == LengthDelimited)
                strings.emplace_back(reinterpret_cast<const char*>(data + offset), static_cast<std::size_t>(value));
            return true;
        });
        return strings;
    }

private:
    enum WireType : std::uint32_t {
        Varint = 0,
        Fixed64 = 1,
        LengthDelimited = 2,
        Fixed32 = 5
    };

    [[nodiscard]] bool readVarint(int& offset, std::uint64_t& value) const noexcept
    {
        value = 0;
        for (int shift = 0; shift < 64 && offset < size; shift += 7) {
            const auto byte = data[offset++];
            value |= static_cast<std::uint64_t>(byte & 0x7F) << shift;
            if (!(byte & 0x80))
                return true;
        }
        return false;
    }

    // Goes from field to field, until the callback returns false. For text the value is its length and offset where it starts.
    template <typename Callback>
    void forEachField(Callback callback) const noexcept
    {
        int offset = 0;
        while (offset < size) {
            std::uint64_t key, value = 0;
            if (!readVarint(offset, key))
                return;

            const auto type = static_cast<std::uint32_t>(key & 7);
            int length = 0;
            switch (type) {
            case Varint: if (!readVarint(offset, value)) return; break;
            case Fixed64: length = 8; break;
            case Fixed32: length = 4; break;
            case LengthDelimited:
                if (!readVarint(offset, value) || value > static_cast<std::uint64_t>(size - offset))
                    return;
                length = static_cast<int>(value);
                break;
            default: return;
            }
            if (length > size - offset || !callback(static_cast<std::uint32_t>(key >> 3), type, value, offset))
                return;
            offset += length;
        }
    }

    const std::uint8_t* data;
    int size;
};
