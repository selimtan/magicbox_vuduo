/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ENIGMA_MAGICBOX_COMMAND_H
#define ENIGMA_MAGICBOX_COMMAND_H
#include <atomic>
#include <functional>
#include <lib/base/message.h>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace MagicBox
{
class Task : public sigc::trackable
{
  public:
	struct Result
	{
		std::string value, error;
	};
	Task();
	~Task();
	bool run(std::function<std::string()> work, std::function<void(Result)> completed);
	bool busy() const
	{
		return m_busy;
	}

  private:
	eFixedMessagePump<int> m_pump;
	std::thread m_worker;
	std::atomic<bool> m_busy{false};
	Result m_result;
	std::mutex m_mutex;
	std::function<void(Result)> m_completed;
	void receive(const int &);
};
class Command : public sigc::trackable
{
  public:
	struct Result
	{
		int status = -1;
		std::string output;
		bool timedOut = false;
	};
	using Arguments = std::vector<std::string>;
	Command();
	~Command();
	bool run(std::vector<Arguments> commands, std::function<void(Result)> completed,
			 int timeoutSeconds = 600);
	bool busy() const
	{
		return m_busy;
	}

  private:
	eFixedMessagePump<int> m_pump;
	std::thread m_worker;
	std::atomic<bool> m_busy{false}, m_stop{false};
	std::mutex m_mutex;
	Result m_result;
	std::function<void(Result)> m_completed;
	void receive(const int &);
};
} // namespace MagicBox
#endif
