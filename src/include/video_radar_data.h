#ifndef VIDEO_RADAR_DATA_H
#define VIDEO_RADAR_DATA_H

#include <stdint.h>
#include <vector>

struct VideoRadarData {
    uint16_t sequence;
    double azimuth; // degrees
    std::vector<uint8_t> cells; // video data
};

using RawPacket = std::vector<char>;
using DecodedImage = std::vector<unsigned char>;

#endif // VIDEO_RADAR_DATA_H