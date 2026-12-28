#include "loading.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace mssm {

// ------------------------------------------------------------- LoadingJob

void LoadingJob::tryToRead()
{
    try {
        read();
    }
    catch (...) {
        error = std::current_exception();
    }
}

void LoadingJob::tryToSend(int64_t& bytesLeft)
{
    bool isSent = true;
    if (!error) {
        try {
            isSent = send(bytesLeft);
        }
        catch (...) {
            error = std::current_exception();
        }
    }
    if (isSent) {
        stage = Stage::Done;
    }
}

void LoadingJob::runNow()
{
    tryToRead();
    int64_t bytesLeft = std::numeric_limits<int64_t>::max();
    tryToSend(bytesLeft);
}

void LoadingJob::throwIfFailed() const
{
    if (error) {
        std::rethrow_exception(error);
    }
}

// ------------------------------------------------------- BackgroundLoader

BackgroundLoader::~BackgroundLoader()
{
    {
        std::lock_guard lock(mutex);
        isStopping = true;
    }
    jobAdded.notify_all();
    for (auto& thread : threads) {
        thread.join();
    }
}

void BackgroundLoader::add(JobPtr job)
{
    bool needsThread{};
    {
        std::lock_guard lock(mutex);
        queue.push_back(std::move(job));
        needsThread = queue.size() > numIdle;
    }
    numUnfinished++;
    jobAdded.notify_one();

    // Leave a core for the program
    unsigned maxThreads = std::clamp(std::thread::hardware_concurrency(), 2u, 5u) - 1;
    if (needsThread && threads.size() < maxThreads) {
        threads.emplace_back([this] { readJobsInQueue(); });
    }
}

// What each thread does
void BackgroundLoader::readJobsInQueue()
{
    std::unique_lock lock(mutex);
    while (true) {
        numIdle++;
        jobAdded.wait(lock, [this] { return isStopping || !queue.empty(); });
        numIdle--;
        if (isStopping) {
            return;
        }
        JobPtr job = std::move(queue.front());
        queue.pop_front();
        job->stage = LoadingJob::Stage::Reading;

        lock.unlock();
        if (job.use_count() > 1) { // otherwise, the program doesn't want it anymore
            job->tryToRead();
        }
        lock.lock();

        job->stage = LoadingJob::Stage::Sending;
        readJobs.push_back(std::move(job)); // the main thread also deletes it, because it can have textures
        jobRead.notify_all();
    }
}

void BackgroundLoader::send(const JobPtr& job, int64_t& bytesLeft)
{
    job->tryToSend(bytesLeft);
    if (job->isDone()) {
        numUnfinished--;
    }
}

void BackgroundLoader::sendSome()
{
    int64_t bytesLeft = BytesPerFrame;
    while (bytesLeft > 0) {
        if (!sending) {
            std::lock_guard lock(mutex);
            if (readJobs.empty()) {
                return;
            }
            sending = std::move(readJobs.front());
            readJobs.pop_front();
        }
        if (sending.use_count() == 1) { // the program doesn't want it anymore
            numUnfinished--;
            sending.reset();
            continue;
        }
        send(sending, bytesLeft);
        if (sending->isDone()) {
            sending.reset();
        }
    }
}

void BackgroundLoader::finish(const JobPtr& job)
{
    if (job->isDone()) {
        return;
    }
    {
        std::unique_lock lock(mutex);
        if (std::erase(queue, job) > 0) {
            // Other files can be ahead of it, so don't wait for a thread
            lock.unlock();
            job->tryToRead();
        }
        else {
            jobRead.wait(lock, [&] { return job->stage != LoadingJob::Stage::Reading; });
            std::erase(readJobs, job);
        }
    }
    if (sending == job) {
        sending.reset();
    }
    int64_t bytesLeft = std::numeric_limits<int64_t>::max();
    send(job, bytesLeft);
}

} // namespace mssm
