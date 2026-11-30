#include "BlobDetector.h"

// Color ----------------------------------------------------------------------------------------------------------->

color_RGB565 BlobDetector::trackColor;
int BlobDetector::threshold = 0;
int BlobDetector::distThreshold = 0;
bool BlobDetector::rectangle = true;
bool BlobDetector::mask = true;

color_RGB565::color_RGB565(int i_r, int i_g, int i_b){
  r = std::max(std::min(i_r, 31),0);
  g = std::max(std::min(i_g, 63),0);
  b = std::max(std::min(i_b, 31),0);
  bits = ((g << 13) & (0b111 < 13)) | b << 8 | r << 3 | (g >> 3);
}

// r: 32, g: 64 b: 32
// format: 1: gggbbbbb 0: rrrrrggg
color_RGB565::color_RGB565(uint16_t pixel){
  uint8_t b0 = pixel & 0xFF;
  uint8_t b1 = (pixel >> 8) & 0xFF;
  r = (b0 >> 3) & 0b00011111;
  g = ((b0 << 3) & 0b00111000) | ((b1 >> 5) & 0b00000111);
  b = b1 & 0b00011111;
  bits = pixel;
}

// int color_RGB565::distSq(const color_RGB565 &color1, const color_RGB565 &color2){
//   int dr = color1.r - color2.r;
//   int dg = color1.g - color2.g;
//   int db = color1.b - color2.b;
//   return dr * dr + dg * dg + db * db;
// }

int color_RGB565::distSq(const color_RGB565 &color1, const color_RGB565 &color2){
  int h1, h2, s1, s2, l1, l2;
  color1.toHsl(h1, s1, l1);
  color2.toHsl(h2, s2, l2);
  int dh = h1 - h2;
  int ds = s1 - s2;
  int dl = l1 - l2;
  return dh * dh + ds * ds + dl * dl;
}

// convert a single pixel
void color_RGB565::toHsl(int& h, int& s, int& l) const {
  uint8_t b0 = bits & 0xFF;
  uint8_t b1 = (bits >> 8) & 0xFF;
  // all 64 bits
  int r = (b0 >> 2) & 0b00111110;
  int g = ((b0 << 3) & 0b00111000) | ((b1 >> 5) & 0b00000111);
  int b = (b1 << 1) & 0b00111110;

  int cmax = std::max({r, g, b});
  int cmin = std::min({r, g, b});
  int d = cmax - cmin;

  h = 0;
  if (d != 0) {
    if (cmax == r) {
      h = (60 * (g - b)) / d;
    } else if (cmax == g) {
      h = (60 * (b - r)) / d + 120;
    } else {
      h = (60 * (r - g)) / d + 240;
    }
  }
  if (h < 0) h += 360;

  l = (cmax + cmin) >> 1;
  s = (d == 0) ? 0 : (d * 100) / (63 - std::abs(cmax + cmin - 63));
}

// Blob ----------------------------------------------------------------------------------------------------------->

Blob::Blob(int x, int y, int i_distThresholdSq): minx(x), miny(y), maxx(x), maxy(y), distThresholdSq(i_distThresholdSq), weight(0) {}

// add cood to blob
void Blob::add(int x, int y) {
  if (x < minx) minx = x;
  else if (x > maxx) maxx = x;
  if (y < miny) miny = y;
  else if (y > maxy) maxy = y;
  weight += 1;
}

// useful for when we check the proximity later on
int Blob::size() const {
  return (maxx-minx)*(maxy-miny);
}

// center of blob is taken as the middle of the rect (instead of weighted center)
// Useful for tracking the angle of object from robot later on
void Blob::getCenter(float &x, float &y) const {
  x = (maxx - minx)* 0.5f + minx;
  y = (maxy - miny)* 0.5f + miny;    
}

bool Blob::isNear(int x, int y) const {
  int cx = (x < minx) ? minx : ((x > maxx) ? maxx : x);
  int cy = (y < miny) ? miny : ((y > maxy) ? maxy : y);
  int dx = cx - x;
  int dy = cy - y;
  return (dx * dx + dy * dy) < distThresholdSq;
}

// Blob detector ----------------------------------------------------------------------------------------------------------->

BlobDetector::BlobDetector(color_RGB565 i_trackColor, int i_threshold, int i_distThreshold, bool i_mask, bool i_rectangle){
  trackColor = i_trackColor;
  threshold = i_threshold;
  distThreshold = i_distThreshold;
  rectangle = i_rectangle;
  mask = i_mask;
}

// assumes frame is RGB565
int BlobDetector::setTrackColor(uint16_t color){
  trackColor = color_RGB565(color);
  return 0;
}

int BlobDetector::setThreshold(int i_threshold){
  threshold = i_threshold;
  return 0;
}

int BlobDetector::setDistThreshold(int i_dist_threshold){
  distThreshold = i_dist_threshold;
  return 0;
}

int BlobDetector::setRectangle(bool i_rectangle)
{
  rectangle = i_rectangle;
  return 0;
}

int BlobDetector::setMask(bool i_mask)
{
  mask = i_mask;
  return 0;
}

int BlobDetector::getTrackColor()
{
  return trackColor.bits;
}

int BlobDetector::getThreshold()
{
  return threshold;
}

int BlobDetector::getDistThreshold()
{
  return distThreshold;
}

int BlobDetector::getRectangle()
{
  return rectangle;
}

int BlobDetector::getMask()
{
  return mask;
}

int BlobDetector::detectBlobs(camera_fb_t* frame, std::vector<Blob> &currentBlobs){
  /*
    for every pixel in the image
    get the rgb
    find the distance of the rgb from the ideal
    if within the threshold, check if the blob is near the current blobs. 
      If true, then add pixel to blob. 
      Else, create a new blob and add it inside the new blob

    To be improved: 
    1) we can turn the image hsl, then check for threshold. Right now, we dont convert to hsl, so our threshold isnt very color accurate
    2) The center is unweighted, so if the colors are unevenly detected, bad stuff could happen (a lot of jitter in the angle)
    3) Its annoying to tweak and recompile the thresholds. Would be good to have a tool to change it
    
  */
  const int thresholdSq = threshold * threshold;
  const int distThresholdSq = distThreshold * distThreshold;
  const int width = frame->width;
  const int height = frame->height;
  uint16_t *pixels = reinterpret_cast<uint16_t *>(frame->buf);

  for (int y = 0; y < height; y++ ) {
    int rowOffset = y * width;
    for (int x = 0; x < width; x++ ) {
      int idx = rowOffset + x; // each pix 2 bytes
      // What is current color
      
      int dSq = color_RGB565::distSq(color_RGB565(pixels[idx]), trackColor);
      
      if (dSq < thresholdSq) {
        if (mask){
          pixels[idx] = trackColor.bits;
        }
        bool found = false;
        for (Blob &b : currentBlobs) {
          if (b.isNear(x, y)) {
            b.add(x, y);
            found = true;
            break;
          }
        }
        if (!found) {
          currentBlobs.push_back(Blob(x, y, distThresholdSq));
        }
      }
    }
  }
  // _removeSmallBlobs(currentBlobs);
  int heavy_idx = _getHeaviestBlob(currentBlobs);
  if (rectangle){
    if (heavy_idx >= 0){
      Blob& heavy = currentBlobs[heavy_idx];
      _drawRec(heavy.minx, heavy.maxx, heavy.miny, heavy.maxy, frame);
    }
  }
  return heavy_idx;
  // for (const Blob &b : currentBlobs){
  //   _drawRec(b.minx, b.maxx, b.miny, b.maxy, frame);
  // }
}

void BlobDetector::_removeSmallBlobs(std::vector<Blob> &currentBlobs){
  for (int i = currentBlobs.size()-1; i >= 0; i--) {
    if (currentBlobs[i].size() < 500) {
      currentBlobs.erase(currentBlobs.begin() + i);
    }
  }
}

// would be better if it was a heap
  int BlobDetector::_getHeaviestBlob(std::vector<Blob> &currentBlobs){
  int heaviest = -1;
  int weight = 0;
  for (int i = 0; i < currentBlobs.size(); i++) {
    Blob& currentBlob = currentBlobs[i];
    if (currentBlob.weight > weight) {
      weight = currentBlob.weight;
      heaviest = i;
    }
  }
  return heaviest;
}

void BlobDetector::_drawHorLine(int y, int x1, int x2, camera_fb_t* frame){
  uint16_t *pixels = reinterpret_cast<uint16_t *>(frame->buf);
  int initial = y * frame->width + x1;
  for (int x = 0; x <= x2 - x1; x++) {
    pixels[initial + x] = 0x0;
  }
}

void BlobDetector::_drawVerLine(int x, int y1, int y2, camera_fb_t* frame){
  uint16_t *pixels = reinterpret_cast<uint16_t *>(frame->buf);
  int width = frame->width;
  int initial = y1 * width + x;
  for (int y = 0; y <= y2 - y1; y++) {
    pixels[initial + y * width] = 0x0;
  }
}

void BlobDetector::_drawRec(int x1, int x2, int y1, int y2, camera_fb_t* frame){
  _drawHorLine(y1, x1, x2, frame);
  _drawHorLine(y2, x1, x2, frame);
  _drawVerLine(x1, y1, y2, frame);
  _drawVerLine(x2, y1, y2, frame);
}
