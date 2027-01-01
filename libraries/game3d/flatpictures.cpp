#include "flatpictures.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <future>
#include <limits>
#include <new>
#include <numbers>
#include <thread>

#include "canvas3d.h"

namespace mssm {

namespace {

constexpr int PicturesInRow = FarPicture::PicturesInRow;
constexpr int NumSides = PicturesInRow * PicturesInRow;
constexpr int PictureSize = 128; // wide and high
constexpr int SamplesInRow = 2;  // in each pixel
constexpr int NumSamples = PictureSize * SamplesInRow;

// The fewest triangles for which it's worth it
constexpr size_t ManyTriangles = 500;

// Empty space around the model, so that the smaller copies of a picture don't mix with the ones next to it
constexpr double Margin = 1.08;

struct FloatColor {
    float r{0}, g{0}, b{0}, a{0};
};

// A picture and its smaller copies, as the graphics card makes them, but what is see-through doesn't change the color
class ReadablePicture {
    struct Copy {
        int                     width, height;
        std::vector<FloatColor> pixels;
    };
    std::vector<Copy> copies;

public:
    explicit ReadablePicture(const PictureData& picture)
    {
        Copy whole{picture.width, picture.height, {}};
        whole.pixels.reserve(static_cast<size_t>(picture.width) * picture.height);
        for (int i = 0; i < picture.width * picture.height; i++) {
            const Color& c = picture.pixels[i];
            whole.pixels.push_back({c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f});
        }
        copies.push_back(std::move(whole));
        while (copies.back().width > 1 || copies.back().height > 1) {
            const Copy& from = copies.back();
            Copy        half{std::max(from.width / 2, 1), std::max(from.height / 2, 1), {}};
            half.pixels.reserve(static_cast<size_t>(half.width) * half.height);
            for (int y = 0; y < half.height; y++) {
                for (int x = 0; x < half.width; x++) {
                    FloatColor sum;
                    for (int i = 0; i < 4; i++) {
                        const FloatColor& c = from.pixels[std::min(2 * y + i / 2, from.height - 1) * from.width + std::min(2 * x + i % 2, from.width - 1)];
                        const float       weight = c.a + 1e-4f;
                        sum = {sum.r + weight * c.r, sum.g + weight * c.g, sum.b + weight * c.b, sum.a + weight};
                    }
                    half.pixels.push_back({sum.r / sum.a, sum.g / sum.a, sum.b / sum.a, sum.a / 4});
                }
            }
            copies.push_back(std::move(half));
        }
    }

    double area() const { return static_cast<double>(copies[0].width) * copies[0].height; }

    // The copy that has about as many pixels as there are samples
    int copyFor(double pixelsInSample) const
    {
        return static_cast<int>(std::clamp(std::log2(std::max(pixelsInSample, 1.0)) / 2, 0.0, static_cast<double>(copies.size() - 1)));
    }

    const FloatColor& at(double u, double v, int number) const
    {
        const Copy& copy = copies[number];
        const int   x = std::min(static_cast<int>((u - std::floor(u)) * copy.width), copy.width - 1); // it repeats
        const int   y = std::min(static_cast<int>((v - std::floor(v)) * copy.height), copy.height - 1);
        return copy.pixels[y * copy.width + x];
    }
};

// The nearest thing in a part of a pixel
struct Sample {
    float      depth{-std::numeric_limits<float>::max()}; // in front of the middle
    FloatColor color;
    Vec3f      normal; // to the right, up and to the camera
};

// Takes one picture at a time
class Camera {
    const double radius;
    const double halfHeight;
    Vec3d        right;
    Vec3d        toCamera;

    struct Corner {
        double x, y; // in samples
        double depth;
        Vec3d  normal;
    };

    Corner cornerOf(const Vertex3dUV& vertex) const
    {
        const Vec3d pos{vertex.pos};
        const Vec3d normal{vertex.normal};
        return {(dotProduct(pos, right) / radius + 1) / 2 * NumSamples, (1 - pos.y / halfHeight) / 2 * NumSamples, dotProduct(pos, toCamera),
                {dotProduct(normal, right), normal.y, dotProduct(normal, toCamera)}};
    }

public:
    std::vector<Sample> samples;

    Camera(double radius, double halfHeight) : radius{radius}, halfHeight{halfHeight} {}

    void lookFrom(double angle)
    {
        right = {std::cos(angle), 0, -std::sin(angle)};
        toCamera = {std::sin(angle), 0, std::cos(angle)};
        samples.assign(NumSamples * NumSamples, {});
    }

    void draw(const Vertex3dUV& v0, const Vertex3dUV& v1, const Vertex3dUV& v2, const ReadablePicture* picture, double cutOut)
    {
        const Corner a = cornerOf(v0);
        const Corner b = cornerOf(v1);
        const Corner c = cornerOf(v2);
        const double area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::abs(area) < 1e-9 || (cutOut <= 0 && area > 0)) { // y goes down, so this is the back
            return;
        }
        int copy = 0;
        if (picture) {
            const double inPicture = std::abs((v1.uv.x - v0.uv.x) * (v2.uv.y - v0.uv.y) - (v1.uv.y - v0.uv.y) * (v2.uv.x - v0.uv.x)) * picture->area();
            copy = picture->copyFor(inPicture / std::abs(area));
        }
        const double leastAlpha = cutOut / (1 + 0.25 * copy); // as in cutouts.wgsl

        // Which way the whole triangle faces. Both sides of a leaf show, as in seenSide in cutouts.wgsl.
        Vec3d side = crossProduct(Vec3d{v1.pos - v0.pos}, Vec3d{v2.pos - v0.pos});
        side = Vec3d{dotProduct(side, right), side.y, dotProduct(side, toCamera)}.unit();
        side = side * (side.z < 0 ? -1 : 1);

        auto low = [](double p, double q, double r) { return std::max(static_cast<int>(std::floor(std::min({p, q, r}))), 0); };
        auto high = [](double p, double q, double r) { return std::min(static_cast<int>(std::ceil(std::max({p, q, r}))), NumSamples - 1); };
        for (int y = low(a.y, b.y, c.y); y <= high(a.y, b.y, c.y); y++) {
            for (int x = low(a.x, b.x, c.x); x <= high(a.x, b.x, c.x); x++) {
                const double px = x + 0.5;
                const double py = y + 0.5;
                const double ofB = ((px - a.x) * (c.y - a.y) - (py - a.y) * (c.x - a.x)) / area;
                const double ofC = ((b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x)) / area;
                const double ofA = 1 - ofB - ofC;
                if (ofA < 0 || ofB < 0 || ofC < 0) {
                    continue;
                }
                const auto depth = static_cast<float>(ofA * a.depth + ofB * b.depth + ofC * c.depth);
                Sample&    sample = samples[y * NumSamples + x];
                if (depth <= sample.depth) {
                    continue;
                }
                const auto& ca = v0.color;
                const auto& cb = v1.color;
                const auto& cc = v2.color;
                auto        mix = [&](double p, double q, double r) { return static_cast<float>(ofA * p + ofB * q + ofC * r); };
                FloatColor  color{mix(ca.x, cb.x, cc.x), mix(ca.y, cb.y, cc.y), mix(ca.z, cb.z, cc.z), mix(ca.w, cb.w, cc.w)};
                if (picture) {
                    const FloatColor& paint = picture->at(mix(v0.uv.x, v1.uv.x, v2.uv.x), mix(v0.uv.y, v1.uv.y, v2.uv.y), copy);
                    color = {color.r * paint.r, color.g * paint.g, color.b * paint.b, color.a * paint.a};
                }
                if (color.a < leastAlpha) {
                    continue;
                }
                Vec3d normal = a.normal * ofA + b.normal * ofB + c.normal * ofC;
                if (cutOut > 0) {
                    normal = normal - side * (2 * std::min(dotProduct(normal, side), 0.0));
                }
                sample = {depth, color, Vec3f{normal}};
            }
        }
    }
};

PictureData emptyPicture()
{
    constexpr int Size = PicturesInRow * PictureSize;
    PictureData   picture;
    picture.width = Size;
    picture.height = Size;
    picture.pixels.reset(static_cast<Color*>(std::malloc(sizeof(Color) * Size * Size)));
    if (!picture.pixels) {
        throw std::bad_alloc();
    }
    return picture;
}

int toByte(double value) { return static_cast<int>(std::lround(std::clamp(value, 0.0, 1.0) * 255)); }

// Every sample that hits something has the same share of a pixel
void copyTo(FlatPictures& result, int side, const std::vector<Sample>& samples)
{
    const int left = side % PicturesInRow * PictureSize;
    const int top = side / PicturesInRow * PictureSize;
    for (int y = 0; y < PictureSize; y++) {
        for (int x = 0; x < PictureSize; x++) {
            FloatColor color;
            Vec3d      normal;
            double     depth = 0;
            int        count = 0;
            for (int i = 0; i < SamplesInRow * SamplesInRow; i++) {
                const Sample& sample = samples[(y * SamplesInRow + i / SamplesInRow) * NumSamples + x * SamplesInRow + i % SamplesInRow];
                if (sample.color.a > 0) {
                    color = {color.r + sample.color.r, color.g + sample.color.g, color.b + sample.color.b, 0};
                    normal = normal + Vec3d{sample.normal};
                    depth += sample.depth;
                    count++;
                }
            }
            const size_t pixel = static_cast<size_t>(top + y) * result.colors.width + left + x;
            if (count == 0) {
                result.colors.pixels[pixel] = Color(0, 0, 0, 0);
                result.bumps.pixels[pixel] = Color(128, 128, 255, 128);
                continue;
            }
            const double length = std::max(normal.magnitude(), 1e-9);
            result.colors.pixels[pixel] = Color(toByte(color.r / count), toByte(color.g / count), toByte(color.b / count),
                                                toByte(static_cast<double>(count) / (SamplesInRow * SamplesInRow)));
            result.bumps.pixels[pixel] = Color(toByte(0.5 + 0.5 * normal.x / length), toByte(0.5 + 0.5 * normal.y / length), toByte(0.5 + 0.5 * normal.z / length),
                                               toByte(0.5 + 0.5 * depth / count / result.radius));
        }
    }
}

// What is see-through gets the average color, because it still mixes with the edges of leaves
void fillGaps(PictureData& picture)
{
    const int numPixels = picture.width * picture.height;
    double    sum[4]{};
    for (int i = 0; i < numPixels; i++) {
        const Color& c = picture.pixels[i];
        sum[0] += c.r * c.a;
        sum[1] += c.g * c.a;
        sum[2] += c.b * c.a;
        sum[3] += c.a;
    }
    if (sum[3] <= 0) {
        return;
    }
    const Color average(static_cast<int>(sum[0] / sum[3]), static_cast<int>(sum[1] / sum[3]), static_cast<int>(sum[2] / sum[3]), 0);
    for (int i = 0; i < numPixels; i++) {
        if (picture.pixels[i].a == 0) {
            picture.pixels[i] = average;
        }
    }
}

// Several squares on top of each other, so the wind can bend it
Triangles makeCard(double radius, double halfHeight)
{
    constexpr int NumSquares = 4;
    Triangles     card;
    for (int row = 0; row <= NumSquares; row++) {
        const double up = static_cast<double>(row) / NumSquares;
        for (int side = 0; side < 2; side++) {
            // The shader only uses the height and the uv. The rest makes the box around the card as large as it can be.
            const Vec3d pos{side == 0 ? -radius : radius, (2 * up - 1) * halfHeight, row % 2 == 0 ? -radius : radius};
            card.vertices.push_back(Vertex3dUV{pos, Vec3d{0, 0, 1}, WHITE, Vec2f{static_cast<float>(side), static_cast<float>(1 - up)}});
        }
        if (row > 0) {
            const auto first = static_cast<uint32_t>(2 * row - 2);
            card.indices.insert(card.indices.end(), {first, first + 1, first + 3, first, first + 3, first + 2});
        }
    }
    return card;
}

} // namespace

std::optional<FlatPictures> takeFlatPictures(const std::vector<ModelPart>& parts, const std::vector<ModelPicture>& pictures)
{
    size_t numTriangles = 0;
    double radius = 0;
    double halfHeight = 0;
    double roughness = 1;
    bool   hasLeaves = false;
    for (const ModelPart& part : parts) {
        if (!part.skinned.indices.empty()) {
            return {}; // it can move
        }
        numTriangles += part.triangles.indices.size() / 3;
        for (const Vertex3dUV& vertex : part.triangles.vertices) {
            radius = std::max<double>(radius, std::hypot(vertex.pos.x, vertex.pos.z));
            halfHeight = std::max<double>(halfHeight, std::abs(vertex.pos.y));
        }
        if (part.cutOut > 0) {
            hasLeaves = true;
            roughness = part.roughnessAndMetal ? 1 : part.roughness.value_or(1);
        }
    }
    if (!hasLeaves || numTriangles < ManyTriangles || radius <= 0 || halfHeight <= 0) {
        return {};
    }

    std::vector<std::optional<ReadablePicture>> readable(pictures.size());
    for (const ModelPart& part : parts) {
        if (part.picture && !readable.at(*part.picture) && pictures[*part.picture].data && pictures[*part.picture].data->pixels) {
            readable[*part.picture].emplace(*pictures[*part.picture].data);
        }
    }

    FlatPictures result{.colors = emptyPicture(), .bumps = emptyPicture(), .card = {}, .radius = radius * Margin, .roughness = roughness};
    // Every thread takes some of the pictures
    const int numThreads = std::clamp(static_cast<int>(std::thread::hardware_concurrency()), 1, NumSides);
    auto      takeSome = [&](int first) {
        Camera camera(result.radius, halfHeight * Margin);
        for (int side = first; side < NumSides; side += numThreads) {
            camera.lookFrom(2 * std::numbers::pi * side / NumSides);
            for (const ModelPart& part : parts) {
                auto&       vertices = part.triangles.vertices;
                const auto* picture = part.picture && readable[*part.picture] ? &*readable[*part.picture] : nullptr;
                for (size_t i = 0; i + 2 < part.triangles.indices.size(); i += 3) {
                    const uint32_t* corner = &part.triangles.indices[i];
                    camera.draw(vertices[corner[0]], vertices[corner[1]], vertices[corner[2]], picture, part.cutOut);
                }
            }
            copyTo(result, side, camera.samples);
        }
    };
    std::vector<std::future<void>> others;
    for (int first = 1; first < numThreads; first++) {
        others.push_back(std::async(std::launch::async, takeSome, first));
    }
    takeSome(0);
    for (auto& other : others) {
        other.get();
    }
    fillGaps(result.colors);
    result.card = makeCard(result.radius, halfHeight * Margin);
    return result;
}

} // namespace mssm
