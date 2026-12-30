#include "canvasimageloader.h"
#include "softwarebackend.h"
#include "stb_image_write.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace mssm;
namespace fs = std::filesystem;

namespace {

// Does what a test tells it to
struct TestJob : LoadingJobOf<int> {
    std::function<void()> whenRead = [] {};
    int                   numPieces{1};
    int64_t               pieceSize{1};
    std::thread::id       readIn;
    std::thread::id       sentIn;
    int                   numSent{0};

    void read() override
    {
        readIn = std::this_thread::get_id();
        whenRead();
    }
    bool send(int64_t& bytesLeft) override
    {
        sentIn = std::this_thread::get_id();
        while (bytesLeft > 0 && numSent < numPieces) {
            bytesLeft -= pieceSize;
            numSent++;
        }
        result = 42;
        return numSent == numPieces;
    }
};

// Threads can wait here until a test lets them go on
class Gate
{
    std::mutex              mutex;
    std::condition_variable changed;
    bool                    isOpen{false};
    int                     numWaiting{0};
public:
    void wait()
    {
        std::unique_lock lock(mutex);
        numWaiting++;
        changed.notify_all();
        changed.wait(lock, [this] { return isOpen; });
    }
    void open()
    {
        std::lock_guard lock(mutex);
        isOpen = true;
        changed.notify_all();
    }
    bool waitForWaiting(int count)
    {
        std::unique_lock lock(mutex);
        return changed.wait_for(lock, std::chrono::seconds(20), [&] { return numWaiting >= count; });
    }
};

// Like a program that keeps drawing. Returns false if it takes too long.
bool loadAll(BackgroundLoader& loader)
{
    auto end = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (loader.numLoading() > 0) {
        if (std::chrono::steady_clock::now() > end) {
            return false;
        }
        loader.sendSome();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return true;
}

std::string messageOf(const std::function<void()>& function)
{
    try {
        function();
    }
    catch (const std::exception& e) {
        return e.what();
    }
    return "";
}

} // namespace

TEST(LoadingTest, ReadsInAnotherThreadAndSendsInThisOne)
{
    auto loader = std::make_shared<BackgroundLoader>();
    auto job = std::make_shared<TestJob>();
    EXPECT_EQ(loader->numLoading(), 0);

    Loading<int> loading(job, loader);
    EXPECT_EQ(loader->numLoading(), 1);
    EXPECT_FALSE(loading.isReady());

    ASSERT_TRUE(loadAll(*loader));
    EXPECT_TRUE(loading.isReady());
    EXPECT_EQ(loading.get(), 42);
    EXPECT_EQ(loading.get(), 42) << "it can be used more than once";
    EXPECT_NE(job->readIn, std::this_thread::get_id());
    EXPECT_EQ(job->sentIn, std::this_thread::get_id());
}

TEST(LoadingTest, SendsOnlySomeInEachFrame)
{
    auto                      loader = std::make_shared<BackgroundLoader>();
    std::vector<Loading<int>> loadings;
    std::vector<std::shared_ptr<TestJob>> jobs;
    for (int i = 0; i < 3; i++) {
        jobs.push_back(std::make_shared<TestJob>());
        jobs.back()->numPieces = 2;
        jobs.back()->pieceSize = BackgroundLoader::BytesPerFrame / 2;
        loadings.emplace_back(jobs.back(), loader);
    }
    auto numSent = [&] { return jobs[0]->numSent + jobs[1]->numSent + jobs[2]->numSent; };

    int last = 0;
    while (loader->numLoading() > 0) {
        loader->sendSome();
        EXPECT_LE(numSent() - last, 2);
        last = numSent();
    }
    EXPECT_EQ(numSent(), 6);
}

TEST(LoadingTest, GetWaits)
{
    auto loader = std::make_shared<BackgroundLoader>();
    auto job = std::make_shared<TestJob>();
    Gate gate;
    job->whenRead = [&] { gate.wait(); };
    job->numPieces = 100;
    job->pieceSize = BackgroundLoader::BytesPerFrame;
    Loading<int> loading(job, loader);
    ASSERT_TRUE(gate.waitForWaiting(1));

    std::thread opener([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        gate.open();
    });
    EXPECT_EQ(loading.get(), 42);
    EXPECT_EQ(job->numSent, 100);
    EXPECT_EQ(loader->numLoading(), 0);
    opener.join();
    loader->sendSome();
    EXPECT_EQ(job->numSent, 100) << "it's sent only once";
    EXPECT_EQ(loader->numLoading(), 0);
}

TEST(LoadingTest, GetFinishesWhatIsPartlySent)
{
    auto loader = std::make_shared<BackgroundLoader>();
    auto job = std::make_shared<TestJob>();
    job->numPieces = 3;
    job->pieceSize = BackgroundLoader::BytesPerFrame;
    Loading<int> loading(job, loader);
    while (job->numSent == 0) {
        loader->sendSome();
    }
    EXPECT_FALSE(loading.isReady());
    EXPECT_EQ(loading.get(), 42);
    loader->sendSome();
    EXPECT_EQ(job->numSent, 3);
    EXPECT_EQ(loader->numLoading(), 0);
}

TEST(LoadingTest, GetDoesNotWaitForTheFilesBeforeIt)
{
    auto loader = std::make_shared<BackgroundLoader>();
    Gate gate;
    std::vector<Loading<int>> slow;
    for (int i = 0; i < 10; i++) { // more than there are threads
        auto job = std::make_shared<TestJob>();
        job->whenRead = [&] { gate.wait(); };
        slow.emplace_back(job, loader);
    }
    auto         job = std::make_shared<TestJob>();
    Loading<int> last(job, loader);
    EXPECT_EQ(last.get(), 42);
    EXPECT_EQ(job->readIn, std::this_thread::get_id());
    EXPECT_EQ(loader->numLoading(), 10);

    gate.open();
    EXPECT_TRUE(loadAll(*loader));
}

TEST(LoadingTest, GetThrowsWhatWentWrong)
{
    auto loader = std::make_shared<BackgroundLoader>();
    auto job = std::make_shared<TestJob>();
    job->whenRead = [] { throw std::invalid_argument("bad file"); };
    Loading<int> loading(job, loader);
    ASSERT_TRUE(loadAll(*loader));
    EXPECT_TRUE(loading.isReady());
    EXPECT_THROW(loading.get(), std::invalid_argument);
    EXPECT_EQ(messageOf([&] { loading.get(); }), "bad file");
    EXPECT_EQ(job->numSent, 0);
}

TEST(LoadingTest, SkipsWhatTheProgramDoesNotWant)
{
    auto loader = std::make_shared<BackgroundLoader>();
    Gate gate;
    std::vector<Loading<int>> slow;
    for (int i = 0; i < 10; i++) {
        auto job = std::make_shared<TestJob>();
        job->whenRead = [&] { gate.wait(); };
        slow.emplace_back(job, loader);
    }
    std::atomic<bool> wasRead{false};
    auto              job = std::make_shared<TestJob>();
    job->whenRead = [&] { wasRead = true; };
    Loading<int> unwanted(std::move(job), loader);
    unwanted = {};

    gate.open();
    EXPECT_TRUE(loadAll(*loader));
    EXPECT_FALSE(wasRead);
}

TEST(LoadingTest, CanOutliveTheLoader)
{
    auto loader = std::make_shared<BackgroundLoader>();
    Gate gate;
    std::atomic<int> numRead{0};
    std::vector<Loading<int>> loadings;
    for (int i = 0; i < 10; i++) {
        auto job = std::make_shared<TestJob>();
        job->whenRead = [&] {
            gate.wait();
            numRead++;
        };
        loadings.emplace_back(job, loader);
    }
    ASSERT_TRUE(gate.waitForWaiting(1));
    std::thread opener([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        gate.open();
    });
    loader.reset(); // like closing the window
    opener.join();
    EXPECT_LT(numRead, 10) << "it doesn't start to read more files";
    EXPECT_TRUE(loadings[0].isReady());
    EXPECT_NE(messageOf([&] { loadings[0].get(); }).find("window was closed"), std::string::npos);
}

TEST(LoadingTest, OfNothingIsNeverReady)
{
    Loading<int> loading;
    EXPECT_FALSE(loading.isReady());
    EXPECT_THROW(loading.get(), std::logic_error);
}

// ---------------------------------------------------------------- pictures

// Remembers the size of each piece
struct PieceBackend : SoftwareBackend {
    std::vector<int64_t> pieces;

    void updateTexture(TextureId id, const CanvasRect& rect, const void* data, int bytesPerRow) override
    {
        SoftwareBackend::updateTexture(id, rect, data, bytesPerRow);
        pieces.push_back(static_cast<int64_t>(rect.height) * bytesPerRow);
    }
    void updateSmallerCopy(TextureId id, int copy, const CanvasRect& rect, const void* data, int bytesPerRow) override
    {
        SoftwareBackend::updateSmallerCopy(id, copy, rect, data, bytesPerRow);
        pieces.push_back(static_cast<int64_t>(rect.height) * bytesPerRow);
    }
};

class LoadingImageTest : public ::testing::Test
{
protected:
    PieceBackend      backend;
    CanvasImageLoader loader{backend};
    fs::path          file = fs::temp_directory_path() / "loading_test.png";

    void TearDown() override
    {
        fs::remove(file);
        EXPECT_TRUE(backend.textures.empty()) << "a texture was not destroyed";
    }

    // Every pixel is different from those around it
    void writePicture(int width, int height, int alpha = 255)
    {
        Image image(loader, width, height, BLACK, true);
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                image.setPixel(x, y, Color(x % 256, y % 256, (x / 256 + y / 256 * 16) % 256, alpha));
            }
        }
        image.save(file.string());
        backend.pieces.clear();
    }

    const std::vector<unsigned char>& pixelsOf(const Image& image) { return backend.textures.at(image.textureIndex()).pixels; }
};

TEST_F(LoadingImageTest, IsTheSameAsLoadingAtOnce)
{
    writePicture(1500, 1301); // 7.4 MB
    Image image(loader, file.string());
    backend.pieces.clear();

    auto loading = Image::startLoading(loader, file.string());
    EXPECT_EQ(loader.numLoading(), 1);
    ASSERT_TRUE(loadAll(*loader.background()));
    ASSERT_TRUE(loading.isReady());
    Image loaded = loading.get();
    EXPECT_EQ(loaded.width(), 1500);
    EXPECT_EQ(loaded.height(), 1301);
    EXPECT_TRUE(loaded.img->isOpaque());
    EXPECT_EQ(loaded.pixels(), nullptr);
    EXPECT_TRUE(pixelsOf(loaded) == pixelsOf(image));
    EXPECT_EQ(backend.textures.at(loaded.textureIndex()).filter, TextureFilter::Smooth);

    EXPECT_EQ(backend.pieces.size(), 2);
    for (int64_t piece : backend.pieces) {
        EXPECT_LT(piece, BackgroundLoader::BytesPerFrame + 1500 * 4);
    }
}

TEST_F(LoadingImageTest, BrightPictureIsTheSameAsLoadingAtOnce)
{
    file.replace_extension(".hdr");
    std::vector<float> values(1501 * 1300 * 3);
    for (size_t i = 0; i < values.size(); i++) {
        values[i] = static_cast<float>(i % 1009) / 100;
    }
    ASSERT_TRUE(stbi_write_hdr(file.string().c_str(), 1501, 1300, 3, values.data()));
    Image image(loader, file.string());
    backend.pieces.clear();

    auto loading = Image::startLoading(loader, file.string());
    ASSERT_TRUE(loadAll(*loader.background()));
    Image loaded = loading.get();
    EXPECT_TRUE(pixelsOf(loaded) == pixelsOf(image));
    EXPECT_EQ(backend.textures.at(loaded.textureIndex()).smallerCopies.size(), 10);
    EXPECT_TRUE(backend.textures.at(loaded.textureIndex()).smallerCopies == backend.textures.at(image.textureIndex()).smallerCopies);
    EXPECT_GE(backend.pieces.size(), 12); // 7.8 MB takes two, and each smaller copy one more
}

TEST_F(LoadingImageTest, UsesItsSettings)
{
    writePicture(30, 20, 100);
    auto cached = Image::startLoading(loader, file.string(), true);
    auto pixelArt = Image::startLoading(loader, file.string(), ImageStyle::pixelArt);
    EXPECT_EQ(cached.get().getPixel(29, 19), Color(29, 19, 0, 100));
    EXPECT_FALSE(cached.get().img->isOpaque());
    EXPECT_EQ(backend.textures.at(pixelArt.get().textureIndex()).filter, TextureFilter::Sharp);
}

TEST_F(LoadingImageTest, SaysTheSameAsLoadingAtOnceIfItFails)
{
    std::string message = messageOf([&] { Image(loader, "no such file.png"); });
    EXPECT_NE(message, "");
    auto loading = Image::startLoading(loader, "no such file.png");
    EXPECT_EQ(messageOf([&] { loading.get(); }), message);
}

TEST_F(LoadingImageTest, FreesWhatIsPartlySentAndNotWanted)
{
    writePicture(1500, 1301);
    auto loading = Image::startLoading(loader, file.string());
    while (backend.pieces.empty()) {
        loader.background()->sendSome();
    }
    EXPECT_EQ(backend.textures.size(), 1);
    EXPECT_FALSE(loading.isReady());
    loading = {};
    loader.background()->sendSome();
    EXPECT_EQ(loader.numLoading(), 0);
}

TEST_F(LoadingImageTest, WorksWithoutABackgroundLoader)
{
    // As in the back end that uses NanoVG
    struct SimpleLoader : ImageLoader {
        CanvasImageLoader& images;
        explicit SimpleLoader(CanvasImageLoader& images) : images{images} {}
        std::shared_ptr<ImageInternal> loadImg(std::string file, bool cachePixels, ImageStyle style) override { return images.loadImg(file, cachePixels, style); }
        std::shared_ptr<ImageInternal> createImg(int, int, Color, bool) override { return nullptr; }
        std::shared_ptr<ImageInternal> initImg(int, int, Color*, bool) override { return nullptr; }
        void saveImg(std::shared_ptr<ImageInternal>, std::string) override {}
    };
    writePicture(30, 20);
    SimpleLoader simple(loader);
    auto         loading = Image::startLoading(simple, file.string(), true);
    EXPECT_TRUE(loading.isReady());
    EXPECT_EQ(simple.numLoading(), 0);
    EXPECT_EQ(loading.get().getPixel(29, 19), Color(29, 19, 0));

    auto missing = Image::startLoading(simple, "no such file.png");
    EXPECT_TRUE(missing.isReady());
    EXPECT_THROW(missing.get(), std::runtime_error);
}
