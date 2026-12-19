#ifndef BLOB_DETECTOR_H
#define BLOB_DETECTOR_H
#include "esp_camera.h"
#include <algorithm>
#include <cstdint>
#include <vector>

struct color_RGB565 {
  int r, g, b, h, s, v;
  uint16_t bits;
  color_RGB565() = default;
  color_RGB565(int i_r, int i_g, int i_b);
  color_RGB565(uint16_t pixel);
private:
  void _toHsv(uint16_t pixel, int& h, int& s, int& v) const;
};

class Blob {
public:
  int minx, miny, maxx, maxy, weight, distThresholdSq;
  bool taken = false;
  Blob(int x, int y, int thresholdSq);
  void add(int x, int y);
  int size() const;
  void getCenter(float& x, float& y) const;
  bool isNear(int x, int y) const;
};

class BlobDetector {
public:
  static color_RGB565 trackColor;
  static int hThreshold, sThreshold, vThreshold, distThreshold;
  static bool mask, rectangle;
  BlobDetector();
  int setTrackColor(uint16_t color);
  int setHThreshold(int value);
  int setSThreshold(int value);
  int setVThreshold(int value);
  int setDistThreshold(int value);
  int setRectangle(bool value);
  int setMask(bool value);
  int getTrackColor();
  int getHThreshold();
  int getSThreshold();
  int getVThreshold();
  int getDistThreshold();
  int getRectangle();
  int getMask();
  int detectBlobs(camera_fb_t* frame, std::vector<Blob>& currentBlobs);
private:
  void _removeSmallBlobs(std::vector<Blob>& currentBlobs);
  int _getHeaviestBlob(std::vector<Blob>& currentBlobs);
  void _drawHorLine(int y, int x1, int x2, camera_fb_t* frame);
  void _drawVerLine(int x, int y1, int y2, camera_fb_t* frame);
  void _drawRec(int x1, int x2, int y1, int y2, camera_fb_t* frame);
};
#endif
