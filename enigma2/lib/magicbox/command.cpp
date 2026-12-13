/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <fcntl.h>
#include <lib/magicbox/command.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
namespace MagicBox
{
Task::Task() : m_pump(eApp, 1)
{
	CONNECT(m_pump.recv_msg, Task::receive);
}
Task::~Task()
{
	if (m_worker.joinable())
		m_worker.join();
}
bool Task::run(std::function<std::string()> work, std::function<void(Result)> completed)
{
	if (m_busy.exchange(true))
		return false;
	if (m_worker.joinable())
		m_worker.join();
	m_completed = std::move(completed);
	try
	{
		m_worker = std::thread(
			[this, work = std::move(work)]()
			{
				Result result;
				try
				{
					result.value = work();
				}
				catch (const std::exception &error)
				{
					result.error = error.what();
				}
				catch (...)
				{
					result.error = "İşlem tamamlanamadı.";
				}
				{
					std::lock_guard<std::mutex> guard(m_mutex);
					m_result = std::move(result);
				}
				m_pump.send(1);
			});
	}
	catch (...)
	{
		m_busy = false;
		m_completed = {};
		throw;
	}
	return true;
}
void Task::receive(const int &)
{
	if (m_worker.joinable())
		m_worker.join();
	Result result;
	{
		std::lock_guard<std::mutex> guard(m_mutex);
		result = std::move(m_result);
	}
	m_busy = false;
	auto completed = std::move(m_completed);
	m_completed = {};
	if (completed)
		completed(std::move(result));
}

Command::Command() : m_pump(eApp, 1)
{
	CONNECT(m_pump.recv_msg, Command::receive);
}
Command::~Command()
{
	m_stop = true;
	if (m_worker.joinable())
		m_worker.join();
}
bool Command::run(std::vector<Arguments> commands, std::function<void(Result)> completed, int timeoutSeconds)
{
	if (m_busy.exchange(true))
		return false;
	if (m_worker.joinable())
		m_worker.join();
	m_stop = false;
	m_completed = std::move(completed);
	m_worker = std::thread(
		[this, commands = std::move(commands), timeoutSeconds]()
		{
			Result result;
			result.status = 0;
			const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(timeoutSeconds);
			for (const auto &command : commands)
			{
				if (command.empty() || command[0].empty() || m_stop)
				{
					result.status = -1;
					break;
				}
				int output[2];
				if (pipe2(output, O_CLOEXEC) < 0)
				{
					result.status = -1;
					break;
				}
				fcntl(output[0], F_SETFL, fcntl(output[0], F_GETFL) | O_NONBLOCK);
				posix_spawn_file_actions_t actions;
				posix_spawn_file_actions_init(&actions);
				posix_spawn_file_actions_addclose(&actions, output[0]);
				posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
				posix_spawn_file_actions_adddup2(&actions, output[1], STDOUT_FILENO);
				posix_spawn_file_actions_adddup2(&actions, output[1], STDERR_FILENO);
				posix_spawn_file_actions_addclose(&actions, output[1]);
				posix_spawnattr_t attributes;
				posix_spawnattr_init(&attributes);
				posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP);
				posix_spawnattr_setpgroup(&attributes, 0);
				std::vector<char *> argv;
				for (const auto &argument : command)
					argv.push_back(const_cast<char *>(argument.c_str()));
				argv.push_back(nullptr);
				pid_t child = -1;
				const int error =
					posix_spawnp(&child, command[0].c_str(), &actions, &attributes, argv.data(), environ);
				posix_spawn_file_actions_destroy(&actions);
				posix_spawnattr_destroy(&attributes);
				close(output[1]);
				if (error)
				{
					close(output[0]);
					result.status = error;
					break;
				}
				int status = 0;
				bool terminated = false;
				while (true)
				{
					char bytes[4096];
					ssize_t count;
					while ((count = read(output[0], bytes, sizeof(bytes))) > 0)
						if (result.output.size() < 256 * 1024)
							result.output.append(bytes, std::min(static_cast<size_t>(count),
																 256 * 1024 - result.output.size()));
					const auto ready = waitpid(child, &status, WNOHANG);
					if (ready == child)
						break;
					if (ready < 0 && errno != EINTR)
					{
						status = -1;
						break;
					}
					if (m_stop || std::chrono::steady_clock::now() > deadline)
					{
						result.timedOut = !m_stop;
						kill(-child, SIGKILL);
						while (waitpid(child, &status, 0) < 0 && errno == EINTR)
						{
						}
						terminated = true;
						break;
					}
					std::this_thread::sleep_for(std::chrono::milliseconds(25));
				}
				char bytes[4096];
				ssize_t count;
				while ((count = read(output[0], bytes, sizeof(bytes))) > 0)
					if (result.output.size() < 256 * 1024)
						result.output.append(
							bytes, std::min(static_cast<size_t>(count), 256 * 1024 - result.output.size()));
				close(output[0]);
				result.status = terminated || status == -1 ? -1
								: WIFEXITED(status)		   ? WEXITSTATUS(status)
														   : 128 + WTERMSIG(status);
				if (result.status)
					break;
			}
			{
				std::lock_guard<std::mutex> guard(m_mutex);
				m_result = std::move(result);
			}
			m_pump.send(1);
		});
	return true;
}
void Command::receive(const int &)
{
	if (m_worker.joinable())
		m_worker.join();
	Result result;
	{
		std::lock_guard<std::mutex> guard(m_mutex);
		result = std::move(m_result);
	}
	m_busy = false;
	auto completed = std::move(m_completed);
	m_completed = {};
	if (completed)
		completed(std::move(result));
}
} // namespace MagicBox
