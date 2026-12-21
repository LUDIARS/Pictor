#include <cmath>
#include <cstdint>
#include <vector>

#ifdef _WIN32
#define PICTOR_EXPORT __declspec(dllexport)
#else
#define PICTOR_EXPORT __attribute__((visibility("default")))
#endif

namespace {
struct DistanceQuery {
    const double* eye;
    const double* forward;
    double distance;
    double sine;
    double cosine;

    bool includes(const double* center, double radius) const {
        const double x = center[0] - eye[0];
        const double y = center[1] - eye[1];
        const double z = center[2] - eye[2];
        const double squared = x*x + y*y + z*z;
        const double limit = distance + radius;
        if (squared > limit*limit) return false;
        const double depth = x*forward[0] + y*forward[1] + z*forward[2];
        const double side = depth*sine + radius;
        if (depth < -radius || side < 0) return false;
        return (squared-depth*depth)*cosine*cosine <= side*side;
    }
};

bool hidden(const double* planes, int blockers, const double* eye, double guard) {
    for (int i = 0; i < blockers; ++i, planes += 16) {
        bool covered = true;
        for (int edge = 0; edge < 4; ++edge) {
            const double* p = planes + 4*edge;
            const double signedDistance = p[0]*eye[0] + p[1]*eye[1] + p[2]*eye[2] + p[3];
            if (signedDistance <= 0.001 + (edge == 0 ? guard : 0.)) {
                covered = false;
                break;
            }
        }
        if (covered) return true;
    }
    return false;
}
}

// Contiguous tables are validated by the host before entry. Each row is visited at most once.
extern "C" PICTOR_EXPORT int partition_query(
    int areas, const double* areaCenters, const double* areaRadii, int rows,
    const int64_t* areaOfRow, const double* centers, const double* radii,
    int blockers, const double* planes, const uint8_t* siteMask,
    const double* eye, const double* forward, double distance, double angle,
    double nearClip, uint8_t* active, int64_t* selected) {
    const DistanceQuery query{eye, forward, distance, std::sin(angle), std::cos(angle)};
    for (int i = 0; i < areas; ++i)
        active[i] = query.includes(areaCenters + 3*i, areaRadii[i]);

    const double guard = nearClip/query.cosine;
    int written = 0;
    for (int i = 0; i < rows; ++i) {
        if (!active[areaOfRow[i]] || (siteMask && !siteMask[i])) continue;
        if (!query.includes(centers + 3*i, radii[i])) continue;
        if (!hidden(planes + static_cast<size_t>(i)*blockers*16, blockers, eye, guard))
            selected[written++] = i;
    }
    return written;
}
