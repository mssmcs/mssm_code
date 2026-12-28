#ifndef LOADING_H
#define LOADING_H

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <vector>

namespace mssm {

// Something to load in two parts: first reading it, and then sending it to the graphics card.
// Programs use Loading, further down.
class LoadingJob
{
    enum class Stage { InQueue, Reading, Sending, Done };

    std::atomic<Stage> stage{Stage::InQueue};
    std::exception_ptr error; // what went wrong, once it's done

    void tryToRead();
    void tryToSend(int64_t& bytesLeft);
    friend class BackgroundLoader;

protected:
    // Reads and decodes the file. This runs in another thread, so it can't use the graphics card
    // or anything else that the program can change.
    virtual void read() = 0;

    // Sends pieces to the graphics card and subtracts their size, until bytesLeft isn't positive
    // or everything is sent. Returns whether everything is sent. This runs in the main thread.
    virtual bool send(int64_t& bytesLeft) = 0;

public:
    LoadingJob() = default;
    virtual ~LoadingJob() = default;

    LoadingJob(const LoadingJob&) = delete;
    LoadingJob& operator=(const LoadingJob&) = delete;

    void runNow(); // all of it, in this thread
    bool isDone() const { return stage == Stage::Done; }
    void throwIfFailed() const;
};

// Reads files in other threads while the program keeps drawing. Everything except for
// LoadingJob::read happens in the main thread.
class BackgroundLoader
{
    using JobPtr = std::shared_ptr<LoadingJob>;

    std::mutex               mutex; // for everything up to isStopping
    std::condition_variable  jobAdded;
    std::condition_variable  jobRead;
    std::deque<JobPtr>       queue;
    std::deque<JobPtr>       readJobs;
    size_t                   numIdle{0};
    bool                     isStopping{false};

    std::vector<std::thread> threads; // as many as there was work for so far
    JobPtr                   sending; // the one that sendSome has started with
    int                      numUnfinished{0};

    void readJobsInQueue();
    void send(const JobPtr& job, int64_t& bytesLeft);
public:
    // A 4096 x 4096 picture has 64 MB. It would take longer than a frame to send it all at once.
    static constexpr int64_t BytesPerFrame = 4 * 1024 * 1024;

    BackgroundLoader() = default;
    ~BackgroundLoader(); // waits for the files that are being read, but not for those in the queue

    BackgroundLoader(const BackgroundLoader&) = delete;
    BackgroundLoader& operator=(const BackgroundLoader&) = delete;

    void add(JobPtr job);
    void sendSome();                // call this once for each frame
    void finish(const JobPtr& job); // waits until the job is done
    int  numLoading() const { return numUnfinished; }
};

template <typename T>
class LoadingJobOf : public LoadingJob
{
public:
    std::optional<T> result; // don't use it before the job is done
};

// A model or picture that is loaded while the program keeps drawing:
//
//     auto castleFile = Model::startLoading(g, "castle.glb", 20);
//     while (g.numLoading() > 0 && g.draw()) {
//         g.text({500, 400}, 30, "Loading...");
//     }
//     Object3d castle(castleFile.get());
//
// Loading goes on in g.draw(), so isReady doesn't change until then.
template <typename T>
class Loading
{
    std::shared_ptr<LoadingJobOf<T>> job;
    std::weak_ptr<BackgroundLoader>  loader;
public:
    Loading() = default; // of nothing, so it's never ready

    // Without a loader, this doesn't return until the job is done
    Loading(std::shared_ptr<LoadingJobOf<T>> job, const std::shared_ptr<BackgroundLoader>& loader)
        : job{std::move(job)}, loader{loader}
    {
        if (loader) {
            loader->add(this->job);
        }
        else {
            this->job->runNow();
        }
    }

    // Whether get can answer without waiting. This is also true if something went wrong.
    bool isReady() const { return job && (job->isDone() || loader.expired()); }

    // Waits until it's ready. If the file couldn't be loaded, this throws the error.
    T get() const
    {
        if (!job) {
            throw std::logic_error("Loading::get has nothing to get. Set it to what startLoading returns first");
        }
        if (!job->isDone()) {
            auto background = loader.lock();
            if (!background) {
                throw std::runtime_error("The window was closed before the file was loaded");
            }
            background->finish(job);
        }
        job->throwIfFailed();
        return *job->result;
    }
};

} // namespace mssm

#endif // LOADING_H
