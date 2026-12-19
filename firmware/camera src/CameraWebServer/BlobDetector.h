#ifndef BLOB_DETECTOR_H
#define BLOB_DETECTOR_H

// Adapted from: Daniel Shiffman, "11.9: Computer Vision: Blob Tracking with Persistence - Processing Tutorial" (2016), http://codingtra.in, http://patreon.com, https://youtu.be
// Modified: Adjusted the code to work for .cpp instead of .pde
#include "esp_camera.h"
#include <algorithm>
#include <cstdint>
#include <vector>

struct color_RGB565 {
public:
    int r;
    int g; 
    int b;
    int h;
    int s; 
    int v;
    uint16_t bits;
    // r: 32, g: 64 b: 32
    // format: 1: gggbbbbb 0: rrrrrggg
    color_RGB565() = default;
    color_RGB565(int i_r, int i_g, int i_b);
    color_RGB565(uint16_t pixel);

private:
    // convert a single pixel
    void _toHsv(uint16_t pixel, int& h, int& s, int& v) const;
};

class Blob {
public:
    int minx;
    int miny;
    int maxx;
    int maxy;
    int weight;
    int distThresholdSq;
    
    bool taken = false;

    Blob(int x, int y, int i_distThresholdSq);

    // add cood to blob
    void add(int x, int y);

    // useful for when we check the proximity later on
    int size() const;
    
    // center of blob is taken as the middle of the rect (instead of weighted center)
    // Useful for tracking the angle of object from robot later on
    void getCenter(float &x, float &y) const;

    bool isNear(int x, int y) const;
};

class BlobDetector{
public:
    static color_RGB565 trackColor; 
    static int hThreshold;
    static int sThreshold;
    static int vThreshold;
    static int distThreshold;
    static bool mask;
    static bool rectangle;

    BlobDetector();

    // assumes frame is RGB565
    int setTrackColor(uint16_t color);
    int setHThreshold(int i_hThreshold);
    int setSThreshold(int i_sThreshold);
    int setVThreshold(int i_vThreshold);
    int setDistThreshold(int i_dist_threshold);
    int setRectangle(bool i_rectangle);
    int setMask(bool i_mask);

    int getTrackColor();
    int getHThreshold();
    int getSThreshold();
    int getVThreshold();
    int getDistThreshold();
    int getRectangle();
    int getMask();

    int detectBlobs(camera_fb_t* frame, std::vector<Blob> &currentBlobs);
private:
    void _removeSmallBlobs(std::vector<Blob> &currentBlobs);
    int _getHeaviestBlob(std::vector<Blob> &currentBlobs);

    void _drawHorLine(int y, int x1, int x2, camera_fb_t* frame);
    void _drawVerLine(int x, int y1, int y2, camera_fb_t* frame);

    void _drawRec(int x1, int x2, int y1, int y2, camera_fb_t* frame);
};

#endif
