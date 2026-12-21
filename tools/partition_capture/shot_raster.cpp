#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#ifdef _WIN32
#define PICTOR_EXPORT __declspec(dllexport)
#else
#define PICTOR_EXPORT __attribute__((visibility("default")))
#endif

namespace {
struct Point { double x, y, z; };

int clip(const Point* input, int count, Point* output, double plane, bool nearPlane) {
    int size = 0;
    for (int i = 0; i < count; ++i) {
        const Point a = input[(i + count - 1) % count], b = input[i];
        const bool aInside = nearPlane ? a.z >= plane : a.z <= plane;
        const bool bInside = nearPlane ? b.z >= plane : b.z <= plane;
        if (aInside != bInside) {
            const double t = (plane-a.z)/(b.z-a.z);
            output[size++] = {a.x+t*(b.x-a.x), a.y+t*(b.y-a.y), plane};
        }
        if (bInside) output[size++] = b;
    }
    return size;
}

void draw(const Point a, const Point b, const Point c, int width, int height,
          int object, float* depth, int* ids) {
    const double area = (b.x-a.x)*(c.y-a.y) - (b.y-a.y)*(c.x-a.x);
    if (std::abs(area) < 1e-12) return;
    const auto bound = [](double x, int maximum) {
        return static_cast<int>(std::clamp(x, 0., static_cast<double>(maximum)));
    };
    const int x0 = bound(std::ceil(std::min({a.x,b.x,c.x})-.5), width);
    const int x1 = bound(std::floor(std::max({a.x,b.x,c.x})-.5)+1, width);
    const int y0 = bound(std::ceil(std::min({a.y,b.y,c.y})-.5), height);
    const int y1 = bound(std::floor(std::max({a.y,b.y,c.y})-.5)+1, height);
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            const double dx = x+.5-a.x, dy = y+.5-a.y;
            const double u = (dx*(c.y-a.y)-dy*(c.x-a.x))/area;
            const double v = ((b.x-a.x)*dy-(b.y-a.y)*dx)/area;
            if (u < 0 || v < 0 || u+v > 1.) continue;
            const double inverseDepth = a.z+u*(b.z-a.z)+v*(c.z-a.z);
            const size_t pixel = static_cast<size_t>(y)*width+x;
            if (inverseDepth > depth[pixel]) {
                depth[pixel] = static_cast<float>(inverseDepth);
                ids[pixel] = object;
            }
        }
    }
}
}

// Bake only. The caller owns all arrays for the duration of this synchronous call.
extern "C" PICTOR_EXPORT int partition_raster(const double* points, uint32_t pointCount,
        const uint32_t* indices, uint32_t count, int object, int width, int height,
        double nearClip, double farClip, float* depth, int* ids) {
    if (count%3 || width <= 0 || height <= 0 || nearClip <= 0 || nearClip >= farClip) return -1;
    for (uint32_t i=0; i<count; i+=3) {
        std::array<Point,8> a{}, b{};
        for (int j=0; j<3; ++j) {
            if (indices[i+j] >= pointCount) return -1;
            const double* p = points + static_cast<size_t>(indices[i+j])*3;
            if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return -1;
            a[j] = {p[0],p[1],p[2]};
        }
        int n = clip(a.data(), 3, b.data(), nearClip, true);
        if (n < 3) continue;
        n = clip(b.data(), n, a.data(), farClip, false);
        for (int j=0; j<n; ++j) {
            const double w = 1./a[j].z;
            a[j] = {width*.5*(1.+a[j].x*w), height*.5*(1.-a[j].y*w), w};
        }
        for (int j=2; j<n; ++j) draw(a[0], a[j-1], a[j], width, height, object, depth, ids);
    }
    return 0;
}
