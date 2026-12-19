#include "BlobDetector.h"

// RGB565 is stored byte-swapped in the camera frame buffer on this project.
color_RGB565::color_RGB565(int i_r, int i_g, int i_b) {
  r = std::max(std::min(i_r, 31), 0);
  g = std::max(std::min(i_g, 63), 0);
  b = std::max(std::min(i_b, 31), 0);
  bits = (uint16_t)(((g & 0x07) << 13) | (b << 8) | (r << 3) | (g >> 3));
  _toHsv(bits, h, s, v);
}

color_RGB565::color_RGB565(uint16_t pixel) {
  uint8_t b0 = pixel & 0xFF;
  uint8_t b1 = (pixel >> 8) & 0xFF;
  r = (b0 >> 3) & 0x1F;
  g = ((b0 << 3) & 0x38) | ((b1 >> 5) & 0x07);
  b = b1 & 0x1F;
  bits = pixel;
  _toHsv(bits, h, s, v);
}

void color_RGB565::_toHsv(uint16_t pixel, int& h, int& s, int& v) const {
  (void)pixel;
  uint8_t b0 = bits & 0xFF;
  uint8_t b1 = (bits >> 8) & 0xFF;
  int rr = (b0 >> 2) & 0x3E;
  int gg = ((b0 << 3) & 0x38) | ((b1 >> 5) & 0x07);
  int bb = (b1 << 1) & 0x3E;
  int cmax = std::max({rr, gg, bb});
  int cmin = std::min({rr, gg, bb});
  int d = cmax - cmin;
  h = 0;
  if (d != 0) {
    if (cmax == rr) h = (60 * (gg - bb)) / d;
    else if (cmax == gg) h = (60 * (bb - rr)) / d + 120;
    else h = (60 * (rr - gg)) / d + 240;
  }
  if (h < 0) h += 360;
  v = cmax;
  s = (cmax == 0) ? 0 : (d * 100) / cmax;
}

Blob::Blob(int x, int y, int thresholdSq)
  : minx(x), miny(y), maxx(x), maxy(y), weight(0), distThresholdSq(thresholdSq) {}

void Blob::add(int x, int y) {
  if (x < minx) minx = x;
  if (x > maxx) maxx = x;
  if (y < miny) miny = y;
  if (y > maxy) maxy = y;
  ++weight;
}

int Blob::size() const { return (maxx - minx) * (maxy - miny); }

void Blob::getCenter(float& x, float& y) const {
  x = (maxx - minx) * 0.5f + minx;
  y = (maxy - miny) * 0.5f + miny;
}

bool Blob::isNear(int x, int y) const {
  int cx = (x < minx) ? minx : ((x > maxx) ? maxx : x);
  int cy = (y < miny) ? miny : ((y > maxy) ? maxy : y);
  int dx = cx - x, dy = cy - y;
  return (dx * dx + dy * dy) < distThresholdSq;
}

BlobDetector::BlobDetector() {}
int BlobDetector::setTrackColor(uint16_t color) { trackColor = color_RGB565(color); return 0; }
int BlobDetector::setHThreshold(int v) { hThreshold = v; return 0; }
int BlobDetector::setSThreshold(int v) { sThreshold = v; return 0; }
int BlobDetector::setVThreshold(int v) { vThreshold = v; return 0; }
int BlobDetector::setDistThreshold(int v) { distThreshold = v; return 0; }
int BlobDetector::setRectangle(bool v) { rectangle = v; return 0; }
int BlobDetector::setMask(bool v) { mask = v; return 0; }
int BlobDetector::getTrackColor() { return trackColor.bits; }
int BlobDetector::getHThreshold() { return hThreshold; }
int BlobDetector::getSThreshold() { return sThreshold; }
int BlobDetector::getVThreshold() { return vThreshold; }
int BlobDetector::getDistThreshold() { return distThreshold; }
int BlobDetector::getRectangle() { return rectangle; }
int BlobDetector::getMask() { return mask; }

int BlobDetector::detectBlobs(camera_fb_t* frame, std::vector<Blob>& currentBlobs) {
  if (!frame || !frame->buf || frame->format != PIXFORMAT_RGB565) return -1;
  currentBlobs.clear(); // Each call represents a new frame.
  const int thresholdSq = distThreshold * distThreshold;
  const int width = frame->width, height = frame->height;
  uint16_t* pixels = reinterpret_cast<uint16_t*>(frame->buf);

  for (int y = 0; y < height; ++y) {
    const int rowOffset = y * width;
    for (int x = 0; x < width; ++x) {
      const int idx = rowOffset + x;
      color_RGB565 pixel(pixels[idx]);
      int dh = abs(pixel.h - trackColor.h);
      dh = std::min(dh, 360 - dh); // Hue is circular.
      int ds = abs(pixel.s - trackColor.s);
      int dv = abs(pixel.v - trackColor.v);
      if (dh < hThreshold && ds < sThreshold && dv < vThreshold) {
        if (mask) pixels[idx] = trackColor.bits;
        bool found = false;
        for (Blob& blob : currentBlobs) {
          if (blob.isNear(x, y)) { blob.add(x, y); found = true; break; }
        }
        if (!found) {
          currentBlobs.emplace_back(x, y, thresholdSq);
          currentBlobs.back().add(x, y); // Count the seed pixel.
        }
      }
    }
  }
  int heavy = _getHeaviestBlob(currentBlobs);
  if (rectangle && heavy >= 0) {
    Blob& b = currentBlobs[heavy];
    _drawRec(b.minx, b.maxx, b.miny, b.maxy, frame);
  }
  return heavy;
}

void BlobDetector::_removeSmallBlobs(std::vector<Blob>& blobs) {
  for (int i = (int)blobs.size() - 1; i >= 0; --i)
    if (blobs[i].size() < 500) blobs.erase(blobs.begin() + i);
}

int BlobDetector::_getHeaviestBlob(std::vector<Blob>& blobs) {
  int best = -1, bestWeight = 0;
  for (int i = 0; i < (int)blobs.size(); ++i) {
    if (blobs[i].weight > bestWeight) { bestWeight = blobs[i].weight; best = i; }
  }
  return best;
}

void BlobDetector::_drawHorLine(int y, int x1, int x2, camera_fb_t* frame) {
  uint16_t* p = reinterpret_cast<uint16_t*>(frame->buf);
  for (int x = x1; x <= x2; ++x) p[y * frame->width + x] = 0;
}
void BlobDetector::_drawVerLine(int x, int y1, int y2, camera_fb_t* frame) {
  uint16_t* p = reinterpret_cast<uint16_t*>(frame->buf);
  for (int y = y1; y <= y2; ++y) p[y * frame->width + x] = 0;
}
void BlobDetector::_drawRec(int x1, int x2, int y1, int y2, camera_fb_t* frame) {
  _drawHorLine(y1, x1, x2, frame); _drawHorLine(y2, x1, x2, frame);
  _drawVerLine(x1, y1, y2, frame); _drawVerLine(x2, y1, y2, frame);
}
