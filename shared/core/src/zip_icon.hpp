#pragma once

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace acl_zip {

struct BitReader {
  const std::uint8_t* data = nullptr;
  std::size_t size = 0;
  std::size_t pos = 0;
  std::uint32_t buffer = 0;
  int count = 0;

  bool bits(int need, std::uint32_t& out) {
    while (count < need) {
      if (pos >= size) {
        return false;
      }
      buffer |= static_cast<std::uint32_t>(data[pos++]) << count;
      count += 8;
    }
    if (need == 32) {
      out = buffer;
    } else {
      out = buffer & ((1u << need) - 1u);
    }
    buffer >>= need;
    count -= need;
    return true;
  }
};

struct Huffman {
  int count[16]{};
  int symbol[288]{};
};

inline bool build_huffman(Huffman& table, const int* lengths, int total_symbols) {
  std::memset(table.count, 0, sizeof(table.count));
  if (total_symbols > 288) {
    return false;
  }
  for (int i = 0; i < total_symbols; ++i) {
    if (lengths[i] < 0 || lengths[i] > 15) {
      return false;
    }
    table.count[lengths[i]] += 1;
  }
  table.count[0] = 0;
  int offsets[16]{};
  int total = 0;
  for (int len = 1; len <= 15; ++len) {
    offsets[len] = total;
    total += table.count[len];
  }
  for (int i = 0; i < total_symbols; ++i) {
    if (lengths[i] != 0) {
      table.symbol[offsets[lengths[i]]++] = i;
    }
  }
  return true;
}

inline int decode_symbol(BitReader& reader, const Huffman& table) {
  int code = 0;
  int first = 0;
  int index = 0;
  for (int len = 1; len <= 15; ++len) {
    std::uint32_t bit = 0;
    if (!reader.bits(1, bit)) {
      return -1;
    }
    code |= static_cast<int>(bit);
    const int count = table.count[len];
    if (code - first < count) {
      return table.symbol[index + (code - first)];
    }
    index += count;
    first += count;
    first <<= 1;
    code <<= 1;
  }
  return -1;
}

inline bool inflate_raw(const std::uint8_t* source, std::size_t source_size, std::vector<std::uint8_t>& output, std::size_t max_output) {
  static const int length_base[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
  static const int length_extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
  static const int dist_base[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
  static const int dist_extra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
  static const int length_order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
  BitReader reader{source, source_size};
  int final_block = 0;
  do {
    std::uint32_t value = 0;
    if (!reader.bits(1, value)) {
      return false;
    }
    final_block = static_cast<int>(value);
    if (!reader.bits(2, value)) {
      return false;
    }
    const int type = static_cast<int>(value);
    if (type == 0) {
      reader.buffer = 0;
      reader.count = 0;
      if (reader.pos + 4 > reader.size) {
        return false;
      }
      const std::uint16_t length = static_cast<std::uint16_t>(reader.data[reader.pos] | (reader.data[reader.pos + 1] << 8));
      const std::uint16_t inverse = static_cast<std::uint16_t>(reader.data[reader.pos + 2] | (reader.data[reader.pos + 3] << 8));
      reader.pos += 4;
      if ((length ^ 0xffffu) != inverse || reader.pos + length > reader.size) {
        return false;
      }
      if (output.size() + length > max_output) {
        return false;
      }
      output.insert(output.end(), reader.data + reader.pos, reader.data + reader.pos + length);
      reader.pos += length;
      continue;
    }
    if (type != 1 && type != 2) {
      return false;
    }
    Huffman literal;
    Huffman distance;
    int lengths[320]{};
    int literal_count = 0;
    int distance_count = 0;
    if (type == 1) {
      for (int i = 0; i <= 143; ++i) lengths[i] = 8;
      for (int i = 144; i <= 255; ++i) lengths[i] = 9;
      for (int i = 256; i <= 279; ++i) lengths[i] = 7;
      for (int i = 280; i <= 287; ++i) lengths[i] = 8;
      literal_count = 288;
      int dist_lengths[32]{};
      for (int i = 0; i < 32; ++i) dist_lengths[i] = 5;
      if (!build_huffman(literal, lengths, literal_count) || !build_huffman(distance, dist_lengths, 32)) {
        return false;
      }
    } else {
      std::uint32_t hlit = 0;
      std::uint32_t hdist = 0;
      std::uint32_t hclen = 0;
      if (!reader.bits(5, hlit) || !reader.bits(5, hdist) || !reader.bits(4, hclen)) {
        return false;
      }
      literal_count = static_cast<int>(hlit) + 257;
      distance_count = static_cast<int>(hdist) + 1;
      const int code_count = static_cast<int>(hclen) + 4;
      if (literal_count > 286 || distance_count > 30) {
        return false;
      }
      int code_lengths[19]{};
      for (int i = 0; i < code_count; ++i) {
        std::uint32_t bits = 0;
        if (!reader.bits(3, bits)) {
          return false;
        }
        code_lengths[length_order[i]] = static_cast<int>(bits);
      }
      Huffman code_table;
      if (!build_huffman(code_table, code_lengths, 19)) {
        return false;
      }
      const int total = literal_count + distance_count;
      int index = 0;
      while (index < total) {
        const int symbol = decode_symbol(reader, code_table);
        if (symbol < 0) {
          return false;
        }
        if (symbol < 16) {
          lengths[index++] = symbol;
          continue;
        }
        int repeat = 0;
        int fill = 0;
        std::uint32_t extra = 0;
        if (symbol == 16) {
          if (index == 0 || !reader.bits(2, extra)) {
            return false;
          }
          repeat = static_cast<int>(extra) + 3;
          fill = lengths[index - 1];
        } else if (symbol == 17) {
          if (!reader.bits(3, extra)) {
            return false;
          }
          repeat = static_cast<int>(extra) + 3;
        } else {
          if (!reader.bits(7, extra)) {
            return false;
          }
          repeat = static_cast<int>(extra) + 11;
        }
        if (index + repeat > total) {
          return false;
        }
        for (int i = 0; i < repeat; ++i) {
          lengths[index++] = fill;
        }
      }
      if (!build_huffman(literal, lengths, literal_count) || !build_huffman(distance, lengths + literal_count, distance_count)) {
        return false;
      }
    }
    for (;;) {
      const int symbol = decode_symbol(reader, literal);
      if (symbol < 0) {
        return false;
      }
      if (symbol < 256) {
        if (output.size() >= max_output) {
          return false;
        }
        output.push_back(static_cast<std::uint8_t>(symbol));
        continue;
      }
      if (symbol == 256) {
        break;
      }
      const int length_index = symbol - 257;
      if (length_index < 0 || length_index >= 29) {
        return false;
      }
      std::uint32_t extra = 0;
      if (length_extra[length_index] > 0 && !reader.bits(length_extra[length_index], extra)) {
        return false;
      }
      const int copy_length = length_base[length_index] + static_cast<int>(extra);
      const int dist_symbol = decode_symbol(reader, distance);
      if (dist_symbol < 0 || dist_symbol >= 30) {
        return false;
      }
      extra = 0;
      if (dist_extra[dist_symbol] > 0 && !reader.bits(dist_extra[dist_symbol], extra)) {
        return false;
      }
      const int copy_distance = dist_base[dist_symbol] + static_cast<int>(extra);
      if (copy_distance <= 0 || static_cast<std::size_t>(copy_distance) > output.size()) {
        return false;
      }
      if (output.size() + copy_length > max_output) {
        return false;
      }
      for (int i = 0; i < copy_length; ++i) {
        output.push_back(output[output.size() - static_cast<std::size_t>(copy_distance)]);
      }
    }
  } while (final_block == 0);
  return true;
}

inline std::uint16_t read_le16(const std::vector<std::uint8_t>& data, std::size_t offset) {
  return static_cast<std::uint16_t>(data[offset] | (data[offset + 1] << 8));
}

inline std::uint32_t read_le32(const std::vector<std::uint8_t>& data, std::size_t offset) {
  return static_cast<std::uint32_t>(data[offset]) | (static_cast<std::uint32_t>(data[offset + 1]) << 8) |
         (static_cast<std::uint32_t>(data[offset + 2]) << 16) | (static_cast<std::uint32_t>(data[offset + 3]) << 24);
}

inline bool read_exact(std::ifstream& stream, std::uint64_t offset, std::uint8_t* buffer, std::size_t size) {
  stream.clear();
  stream.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
  if (!stream) {
    return false;
  }
  stream.read(reinterpret_cast<char*>(buffer), static_cast<std::streamsize>(size));
  return stream.gcount() == static_cast<std::streamsize>(size);
}

inline bool entry_priority(const std::string& name, bool pack_like, int& priority) {
  priority = 100;
  if (pack_like) {
    if (name == "pack.png") {
      priority = 0;
      return true;
    }
    if (name.size() > 9 && name.compare(name.size() - 9, 9, "/pack.png") == 0) {
      priority = 1;
      return true;
    }
  }
  const bool asset_icon = name.rfind("assets/", 0) == 0 && name.size() > 13 && name.compare(name.size() - 9, 9, "/icon.png") == 0 && name.find("/textures/") == std::string::npos && name.find("/lang/") == std::string::npos;
  if (asset_icon) {
    priority = 2;
    return true;
  }
  if (name == "icon.png" || name == "/icon.png") {
    priority = 3;
    return true;
  }
  return false;
}

inline bool read_zip_image(const std::filesystem::path& archive, bool pack_like, std::vector<std::uint8_t>& output, std::size_t max_output) {
  output.clear();
  std::ifstream stream(archive, std::ios::binary);
  if (!stream) {
    return false;
  }
  stream.seekg(0, std::ios::end);
  const std::streamoff end_offset = stream.tellg();
  if (end_offset < 22) {
    return false;
  }
  const std::size_t tail_size = static_cast<std::size_t>(std::min<std::streamoff>(end_offset, 66000));
  std::vector<std::uint8_t> tail(tail_size);
  if (!read_exact(stream, static_cast<std::uint64_t>(end_offset - static_cast<std::streamoff>(tail_size)), tail.data(), tail_size)) {
    return false;
  }
  std::size_t eocd = tail_size;
  for (std::size_t i = tail_size - 22 + 1; i-- > 0;) {
    if (read_le32(tail, i) == 0x06054b50u) {
      eocd = i;
      break;
    }
  }
  if (eocd == tail_size) {
    return false;
  }
  const std::uint16_t entry_count = read_le16(tail, eocd + 10);
  const std::uint32_t central_offset = read_le32(tail, eocd + 16);
  if (entry_count == 0 || entry_count > 60000) {
    return false;
  }
  std::vector<std::uint8_t> central(static_cast<std::size_t>(entry_count) * 46);
  if (!read_exact(stream, central_offset, central.data(), central.size())) {
    return false;
  }
  int best_priority = 100;
  std::uint64_t best_compressed_size = 0;
  std::uint64_t best_uncompressed_size = 0;
  std::uint64_t best_offset = 0;
  int best_method = -1;
  for (std::uint16_t i = 0; i < entry_count; ++i) {
    const std::size_t base = static_cast<std::size_t>(i) * 46;
    if (read_le32(central, base) != 0x02014b50u) {
      continue;
    }
    const int method = read_le16(central, base + 10);
    const std::uint32_t compressed = read_le32(central, base + 20);
    const std::uint32_t uncompressed = read_le32(central, base + 24);
    const std::uint16_t name_length = read_le16(central, base + 28);
    const std::uint16_t extra_length = read_le16(central, base + 30);
    const std::uint16_t comment_length = read_le16(central, base + 32);
    const std::uint32_t local_offset = read_le32(central, base + 42);
    if (name_length == 0 || name_length > 512 || uncompressed == 0 || uncompressed > max_output || compressed > 1024 * 1024) {
      continue;
    }
    std::string name(name_length, '\0');
    if (!read_exact(stream, static_cast<std::uint64_t>(central_offset) + base + 46, reinterpret_cast<std::uint8_t*>(name.data()), name_length)) {
      return false;
    }
    int priority = 100;
    if (!entry_priority(name, pack_like, priority)) {
      continue;
    }
    if (priority >= best_priority) {
      continue;
    }
    best_priority = priority;
    best_compressed_size = compressed;
    best_uncompressed_size = uncompressed;
    best_offset = local_offset;
    best_method = method;
    const std::size_t next = base + 46 + name_length + extra_length + comment_length;
    if (next >= central.size()) {
      break;
    }
  }
  if (best_method < 0 || best_method > 8) {
    return false;
  }
  std::uint8_t local_header[30];
  if (!read_exact(stream, best_offset, local_header, sizeof(local_header)) || read_le32(std::vector<std::uint8_t>(local_header, local_header + 4), 0) != 0x04034b50u) {
    return false;
  }
  std::vector<std::uint8_t> header(local_header, local_header + 30);
  const std::uint16_t local_name_length = read_le16(header, 26);
  const std::uint16_t local_extra_length = read_le16(header, 28);
  const std::uint64_t data_offset = best_offset + 30 + local_name_length + local_extra_length;
  std::vector<std::uint8_t> compressed(static_cast<std::size_t>(best_compressed_size));
  if (!read_exact(stream, data_offset, compressed.data(), compressed.size())) {
    return false;
  }
  if (best_method == 0) {
    output = std::move(compressed);
    return output.size() <= max_output;
  }
  output.clear();
  if (!inflate_raw(compressed.data(), compressed.size(), output, max_output)) {
    output.clear();
    return false;
  }
  return output.size() == static_cast<std::size_t>(best_uncompressed_size);
}


inline bool zip_contains_prefix(const std::filesystem::path& archive, const std::vector<std::string>& prefixes) {
  std::ifstream stream(archive, std::ios::binary);
  if (!stream) return false;
  stream.seekg(0, std::ios::end);
  const std::streamoff end_offset = stream.tellg();
  if (end_offset < 22) return false;
  const std::size_t tail_size = static_cast<std::size_t>(std::min<std::streamoff>(end_offset, 66000));
  std::vector<std::uint8_t> tail(tail_size);
  if (!read_exact(stream, static_cast<std::uint64_t>(end_offset - static_cast<std::streamoff>(tail_size)), tail.data(), tail_size)) return false;
  std::size_t eocd = tail_size;
  for (std::size_t i = tail_size - 22 + 1; i-- > 0;) {
    if (read_le32(tail, i) == 0x06054b50u) { eocd = i; break; }
  }
  if (eocd == tail_size) return false;
  const std::uint16_t entry_count = read_le16(tail, eocd + 10);
  const std::uint32_t central_offset = read_le32(tail, eocd + 16);
  if (entry_count == 0 || entry_count > 12000) return false;
  std::uint64_t pos = static_cast<std::uint64_t>(central_offset);
  for (std::uint16_t i = 0; i < entry_count; ++i) {
    std::vector<std::uint8_t> h(46);
    if (!read_exact(stream, pos, h.data(), 46) || read_le32(h, 0) != 0x02014b50u) return false;
    const std::uint16_t nl = read_le16(h, 28), el = read_le16(h, 30), cl = read_le16(h, 32);
    if (nl > 0 && nl <= 1024) {
      std::string n(nl, '\0');
      if (!read_exact(stream, pos + 46, reinterpret_cast<std::uint8_t*>(n.data()), nl)) return false;
      for (const auto& prefix : prefixes) {
        if (n.rfind(prefix, 0) == 0) return true;
      }
    }
    pos += 46 + nl + el + cl;
  }
  return false;
}

inline bool png_data(const std::vector<std::uint8_t>& bytes) {
  return bytes.size() > 8 && bytes[0] == 0x89 && bytes[1] == 0x50 && bytes[2] == 0x4e && bytes[3] == 0x47;
}

}
