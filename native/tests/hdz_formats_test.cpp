// hdz_formats_test: the HDZero picture formats (hdz.h F60, F90, F54) without recordings.
//  - decode_rows over random picture streams of each format, whole and cut short, stays inside its buffers
//    (built under AddressSanitizer + UBSan) and fills exactly f.w x f.h of the picture
//  - the resampler's narrow band: 17 MS/s out of 40 (27 wide), and a tone at the carrier comes out at 0 Hz
//  - the front end in either band runs on noise without a lock and without a frame
#include <cassert>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#include "blocks.h"
#include "frontend.h"
#include "hdz.h"
#include "resample.h"

namespace {

void test_decode(const hdz::Format &f, std::mt19937 &rng) {
  std::uniform_int_distribution<int> cell(0, 255);
  for (const size_t n : {f.stream, f.stream / 2, size_t(0)}) {
    std::vector<uint8_t> cells(n);
    for (auto &c : cells) c = uint8_t(cell(rng));
    // the decoder's buffer is the largest picture's (F60): mark what lies beyond this format's picture
    std::vector<uint8_t> rgbx(size_t(hdz::W) * hdz::H * 4, 0x5a);
    hdz::decode_frame(f, cells.data(), cells.size(), rgbx.data());
    const size_t used = size_t(f.w) * f.h * 4;
    for (size_t i = 3; i < used; i += 4) assert(rgbx[i] == 0xff);  // every pixel written (alpha 255)
    for (size_t i = used; i < rgbx.size(); i++) assert(rgbx[i] == 0x5a);  // nothing past it
    // rows one at a time (as the radio's decode threads take them) give the same picture
    std::vector<uint8_t> by_rows(rgbx.size(), 0x5a);
    for (int r = 0; r < f.rows; r++) hdz::decode_rows(f, cells.data(), cells.size(), by_rows.data(), r, r + 1);
    assert(std::memcmp(rgbx.data(), by_rows.data(), used) == 0);
  }
  std::printf("decode %d x %d at %d fps: ok\n", f.w, f.h, f.fps);
}

// A tone at offset_hz through the resampler: its output rate, and the tone's frequency there (0 Hz expected).
void test_resampler(bool narrow) {
  const double offset = narrow ? 8e6 : -1.98e6, fs = 40e6;
  hdz::Resampler rs(offset, narrow);
  const size_t pairs = 400000;  // 10 ms
  std::vector<int16_t> iq(2 * pairs);
  for (size_t i = 0; i < pairs; i++) {
    const double ph = 2 * M_PI * offset * double(i) / fs;
    iq[2 * i] = int16_t(std::lrint(8000 * std::cos(ph)));
    iq[2 * i + 1] = int16_t(std::lrint(8000 * std::sin(ph)));
  }
  std::vector<std::complex<float>> out(pairs * hdz::Resampler::UP / hdz::Resampler::DOWN + 2);
  size_t n = 0;
  for (size_t at = 0; at < pairs; at += 4096) n += rs.process(&iq[2 * at], std::min<size_t>(4096, pairs - at), out.data() + n);
  const double rate = double(n) / pairs * fs, want = (narrow ? 17e6 : 27e6);
  assert(std::fabs(rate - want) < want * 1e-3);
  assert(rs.narrow() == narrow);
  // the tone's frequency after the filter has settled: the mean phase step
  std::complex<double> acc = 0;
  for (size_t i = 1000; i + 1 < n; i++) acc += std::complex<double>(out[i + 1]) * std::conj(std::complex<double>(out[i]));
  const double hz = std::arg(acc) / (2 * M_PI) * want;
  assert(std::fabs(hz) < 1e3);
  std::printf("resampler %s: %.2f MS/s, tone at %.1f Hz: ok\n", narrow ? "narrow" : "wide", rate / 1e6, hz);
}

void test_frontend_noise(bool narrow, std::mt19937 &rng) {
  hdz::FrontEnd fe(narrow ? 8e6 : -1.98e6, 8, 1, narrow);
  assert(fe.narrow() == narrow);
  assert(&fe.format() == (narrow ? &hdz::F54 : &hdz::F60));
  std::normal_distribution<float> g(0, 600);
  std::vector<int16_t> iq(2 * 65536);
  size_t frames = 0;
  for (int k = 0; k < 40; k++) {  // ~65 ms
    for (auto &v : iq) v = int16_t(std::lrint(g(rng)));
    fe.push(iq.data(), iq.size() / 2, [&](const uint8_t *, size_t, int, int) { frames++; });
  }
  assert(frames == 0);
  std::printf("front end %s on noise: locked %d, frames %zu: ok\n", narrow ? "narrow" : "wide", int(fe.status().locked), frames);
}

}  // namespace

int main() {
  std::mt19937 rng(7);
  // the formats' shapes: a unit is 2 luma blocks + Cb + Cr, the picture rows x units x 16 x 8 pixels
  for (const hdz::Format *f : {&hdz::F60, &hdz::F90, &hdz::F54}) {
    assert(2 * f->luma + 2 * f->chroma == f->unit);
    assert(f->units * 16 == f->w);
    assert(f->rows * 8 >= f->h && (f->rows - 1) * 8 < f->h);
    assert(f->stream <= size_t(f->rows) * f->units * f->unit);
    assert(f->stream <= hdz::STREAM);
    assert(f->w <= hdz::W && f->h <= hdz::H);
  }
  for (const hdz::Format *f : {&hdz::F60, &hdz::F90, &hdz::F54}) test_decode(*f, rng);
  test_resampler(false);
  test_resampler(true);
  test_frontend_noise(false, rng);
  test_frontend_noise(true, rng);
  std::printf("all ok\n");
  return 0;
}
