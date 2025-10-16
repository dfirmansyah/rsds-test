#ifndef VIDEO_RADAR_DATA_H
#define VIDEO_RADAR_DATA_H

#include <stdint.h>
#include <vector>

struct VideoRadarData {
    uint16_t sequence;
    uint16_t azimuth; // degrees
    std::vector<uint8_t> cells; // video data
};

#endif // VIDEO_RADAR_DATA_H