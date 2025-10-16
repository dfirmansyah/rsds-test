#include "include/spx_packet_processor.h"
#include "include/video_radar_data.h"
#include <iostream>
#include <vector>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <zlib.h>

/**
 * @brief Converts a 16-bit value from network (big-endian) to host endianness.
 * @param value The 16-bit value in big-endian format.
 * @return The 16-bit value in host endianness.
 */
// uint16_t ntohs_custom(uint16_t value) {
//     // This is a common way to handle network-to-host conversion in C/C++
//     // for systems that might be little-endian.
//     return (value << 8) | (value >> 8);
// }

void SpxProcessor::processPacket(Packet &&p)
{
  if (p.data.size() >= MIN_PACKET_SIZE)
  {
    // std::cout << "Processing " << p.data.size() << " bytes \n";

    HeaderData header;
    std::memcpy(&header, p.data.data(), sizeof(HeaderData));

    double azimuth = 0.0;
    azimuth = ntohs_custom(header.azimuth) * (360 / pow(2, 16));

    std::vector<uint8_t> video_cells;
    const std::vector<uint8_t> compressed_data(p.data.begin() + HEADER_SIZE, p.data.end());
    
    uint16_t cells_len = 0;
    if (decompress_video_cells(compressed_data, video_cells))
      cells_len = video_cells.size();

    VideoRadarData result;
    result.azimuth = azimuth;
    result.sequence = header.seq1;
    result.cells = video_cells;

    printf("  sq1: %d, sq2: %d, az: %.4f, vcl: %d \n",
           ntohs_custom(header.seq1),
           ntohs_custom(header.seq2),
           azimuth, cells_len);
  }
}
