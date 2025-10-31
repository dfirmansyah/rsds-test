#ifndef BYTE_DEDCODER_H
#define BYTE_DEDCODER_H

#include <thread>
#include "video_radar_data.h"
#include <zlib.h>

#include <cmath>
#include <cstring>

const int MAX_RANGE_SAMPLES = 2048;
const int HEADER_SIZE = 72;
const int MIN_PACKET_SIZE = HEADER_SIZE + 4;

// Structure to map the SPX header layout for easier access.
// Note: Alignment and padding might be an issue. Direct byte reading is safer.
// For simplicity, we'll define a struct to visualize the layout, but
// we'll rely on direct byte-level access for *actual* field extraction
// to handle the big-endian format and padding correctly.
struct HeaderData
{
  char identifier[4];   // 4s
  uint8_t padding1[4];  // 4x
  uint16_t seq1;        // H
  uint8_t padding2[28]; // 28x
  uint16_t seq2;        // H
  uint8_t padding3[4];  // 4x
  uint16_t azimuth;     // B (Azimuth MSB)
  // uint8_t az_lsb; // B (Azimuth LSB)
  uint8_t padding5[26]; // 26x
};

// using VideoRadarData_ptr = std::unique_ptr<VideoRadarData>;

class ByteDecoder
{
private:
  static const int MAX_RANGE_SAMPLES = 2048;
  static const int HEADER_SIZE = 72;
  static const int MIN_PACKET_SIZE = HEADER_SIZE + 4;

  uint16_t ntohs_custom(uint16_t value)
  {
    // This is a common way to handle network-to-host conversion in C/C++
    // for systems that might be little-endian.
    return (value << 8) | (value >> 8);
  }

  bool decompress_video_cells(std::vector<uint8_t> compressed_data, std::vector<uint8_t> &video_cells)
  {
    video_cells.clear();
    if (compressed_data.empty())
    {
      // No compressed data to process
      return false;
    }

    // Initialize decompression stream
    z_stream strm;
    strm.zalloc = Z_NULL;
    strm.zfree = Z_NULL;
    strm.opaque = Z_NULL;

    // The decompression is expected to produce MAX_RANGE_SAMPLES (2048) bytes
    // We'll use an initial buffer size and potentially resize it.
    std::vector<uint8_t> decompressed_buffer(MAX_RANGE_SAMPLES);
    int ret;

    // Z_OK on success
    // windowBits parameter is set to 15 (default) + 32 (to automatically detect
    // zlib or gzip headers, which is a good practice when unsure of the source).
    if (inflateInit2(&strm, 15 + 32) != Z_OK)
    {
      // printf("Failed to initialize zlib");
      return false;
    }

    strm.avail_in = compressed_data.size();
    strm.next_in = const_cast<Bytef *>(compressed_data.data());

    // Set up output buffer
    strm.avail_out = decompressed_buffer.size();
    strm.next_out = decompressed_buffer.data();

    // Decompress the data
    ret = inflate(&strm, Z_FINISH);

    // Check for decompression errors
    if (ret != Z_STREAM_END)
    {
      // If ret is Z_OK, it might mean more data is expected, but we used Z_FINISH.
      // For a single chunk of compressed data, we expect Z_STREAM_END.
      inflateEnd(&strm);
      // printf("Decompressing data error");
      return false;
    }

    // Actual size of decompressed data
    size_t decompressed_size = decompressed_buffer.size() - strm.avail_out;
    inflateEnd(&strm);

    // 5. Truncate/Pad and store the result
    if (decompressed_size > MAX_RANGE_SAMPLES)
    {
      // Truncate
      video_cells.assign(decompressed_buffer.begin(), decompressed_buffer.begin() + MAX_RANGE_SAMPLES);
    }
    else if (decompressed_size < MAX_RANGE_SAMPLES)
    {
      // Pad with zeros, if the data is truly short, we just take what we have.
      video_cells.assign(decompressed_buffer.begin(), decompressed_buffer.begin() + decompressed_size);
      // Note: If padding with zeros is required, you'd resize the vector here:
      video_cells.resize(MAX_RANGE_SAMPLES, 0);
    }
    else
    {
      // Correct size
      video_cells = std::move(decompressed_buffer);
    }

    return true;
  }

public:
  ByteDecoder() {}

  // virtual ~ByteDecoder() = default;
  virtual ~ByteDecoder() = default;

  // virtual VideoRadarData* processPacket(RawPacket packet) = 0;

  // Class is non-copyable
  // ByteDecoder(const ByteDecoder &) = delete;
  // ByteDecoder &operator=(const ByteDecoder &) = delete;

  VideoRadarData* processPacket(RawPacket packet)
  {
    if (packet.size() < MIN_PACKET_SIZE)
      return nullptr;

    HeaderData header;
    std::memcpy(&header, packet.data(), sizeof(HeaderData));

    double azimuth = 0.0;
    azimuth = ntohs_custom(header.azimuth) * (360 / pow(2, 16));

    std::vector<uint8_t> video_cells;
    const std::vector<uint8_t> compressed_data(packet.begin() + HEADER_SIZE, packet.end());

    uint16_t cells_len = 0;
    if (decompress_video_cells(compressed_data, video_cells))
      cells_len = video_cells.size();

    // VideoRadarData vdr = {header.seq1, azimuth, video_cells};
    // VideoRadarData_ptr result(&vdr);
    // return std::move(vdr);
    return new VideoRadarData{header.seq1, header.azimuth, azimuth, video_cells}; // TODO: Memory leak
  }
}
;

#endif // BYTE_DEDCODER_H