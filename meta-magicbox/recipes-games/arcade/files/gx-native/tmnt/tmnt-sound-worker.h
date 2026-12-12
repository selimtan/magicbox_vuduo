#ifndef MAGICBOX_TMNT_SOUND_WORKER_H
#define MAGICBOX_TMNT_SOUND_WORKER_H

#include <array>
#include <condition_variable>
#include <mutex>
#include <thread>

class TmntSoundWorker {
public:
	struct Controls {
		UINT8 latch = 0;
		bool irq = false;
	};
	using RunSlice = void (*)(Controls, INT32, INT16 *);
	static constexpr int maxSlices = 2048;
	static constexpr int blockSlices = 32;

	explicit TmntSoundWorker(RunSlice run) : execute(run), thread(&TmntSoundWorker::loop, this) {}
	~TmntSoundWorker()
	{
		{
			std::lock_guard<std::mutex> guard(lock);
			closing = true;
		}
		changed.notify_all();
		thread.join();
	}

	void begin(int slices, INT16 *pcm)
	{
		std::lock_guard<std::mutex> guard(lock);
		length = slices;
		samples = pcm;
		published = 0;
		active = true;
	}

	void controls(int slice, Controls controls)
	{
		input[slice] = controls;
		if ((slice + 1) % blockSlices == 0 || slice + 1 == length) {
			{
				std::lock_guard<std::mutex> guard(lock);
				published = slice + 1;
			}
			changed.notify_all();
		}
	}

	void finish()
	{
		std::unique_lock<std::mutex> guard(lock);
		changed.wait(guard, [&] { return !active; });
	}

private:
	void loop()
	{
		magicboxGamePinSound();
		std::unique_lock<std::mutex> guard(lock);
		for (;;) {
			changed.wait(guard, [&] { return closing || (active && published); });
			if (closing) return;
			const int length = this->length;
			const int increment = (3579545 / 60) / length;
			const int remainder = (3579545 / 60) % length;
			int consumed = 0, target = 0, residual = 0;
			INT16 * const samples = this->samples;
			ZetNewFrame();
			while (consumed < length) {
				changed.wait(guard, [&] { return consumed < published; });
				const int limit = published;
				guard.unlock();
				for (; consumed < limit; ++consumed) {
					target += increment;
					residual += remainder;
					if (residual >= length) {
						++target;
						residual -= length;
					}
					execute(input[consumed], target, samples ? samples + 2 * consumed : nullptr);
				}
				guard.lock();
			}
			active = false;
			changed.notify_all();
		}
	}

	RunSlice execute;
	std::array<Controls, maxSlices> input;
	std::mutex lock;
	std::condition_variable changed;
	int length = 0, published = 0;
	INT16 *samples = nullptr;
	bool active = false, closing = false;
	std::thread thread;
};
#endif
