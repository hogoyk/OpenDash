#pragma once

// Jukebox's events (jukebox/events/*.hpp, Event / GlobalEvent): listeners run in the order added; ListenerResult::Stop ends the dispatch
// (NongManager's GetSongInfo listener stops it when nothing changed). listen() returns a handle removing the listener when it goes away; leak() keeps it.

#include <cstdint>
#include <functional>
#include <optional>
#include <type_traits>
#include <string>
#include <utility>
#include <vector>

namespace jukebox
{

class Nongs;
class Song;
namespace index
{
struct IndexSongMetadata;
}

enum class ListenerResult
{
	Propagate,
	Stop
};

template <class Tag, class... Args>
class Event
{
	struct Entry
	{
		uint64_t id;
		std::function<ListenerResult(Args...)> fn;
	};
	static std::vector<Entry>& entries()
	{
		static std::vector<Entry> list;
		return list;
	}
	static uint64_t nextId()
	{
		static uint64_t id = 0;
		return ++id;
	}

public:
	class Handle
	{
	public:
		Handle() = default;
		explicit Handle(uint64_t id) : _id(id) {}
		Handle(const Handle&) = delete;
		Handle& operator=(const Handle&) = delete;
		Handle(Handle&& o) noexcept : _id(std::exchange(o._id, 0)) {}
		Handle& operator=(Handle&& o) noexcept
		{
			if (this != &o)
			{
				reset();
				_id = std::exchange(o._id, 0);
			}
			return *this;
		}
		~Handle() { reset(); }
		void reset()
		{
			if (!_id)
				return;
			auto& list = entries();
			for (auto it = list.begin(); it != list.end(); ++it)
				if (it->id == _id)
				{
					list.erase(it);
					break;
				}
			_id = 0;
		}
		void leak() { _id = 0; }

	private:
		uint64_t _id = 0;
	};

	// a listener returning void always propagates
	template <class F>
	static Handle listen(F&& fn)
	{
		const uint64_t id = nextId();
		if constexpr (std::is_same_v<std::invoke_result_t<F, Args...>, void>)
			entries().push_back({id, [f = std::forward<F>(fn)](Args... a) {
									 f(a...);
									 return ListenerResult::Propagate;
								 }});
		else
			entries().push_back({id, std::function<ListenerResult(Args...)>(std::forward<F>(fn))});
		return Handle(id);
	}

	static void send(Args... args)
	{
		std::vector<uint64_t> ids;
		ids.reserve(entries().size());
		for (auto& e : entries())
			ids.push_back(e.id);
		for (uint64_t id : ids)
		{
			std::function<ListenerResult(Args...)> fn;
			for (auto& e : entries())
				if (e.id == id)
				{
					fn = e.fn;
					break;
				}
			if (fn && fn(args...) == ListenerResult::Stop)
				return;
		}
	}
};

namespace event
{
// SongStateChanged: the active song of a Nongs changed
using SongStateChanged = Event<struct SongStateChangedTag, Nongs*>;
// GetSongInfo(gdId, songName, artistName): getGJSongInfo answered for a song
using GetSongInfo = Event<struct GetSongInfoTag, int, const std::string&, const std::string&>;
using IndexesLoaded = Event<struct IndexesLoadedTag>;
// ManualSongAdded(nongs, song)
using ManualSongAdded = Event<struct ManualSongAddedTag, Nongs*, Song*>;
// NongDeleted(gdId, uniqueId)
using NongDeleted = Event<struct NongDeletedTag, int, const std::string&>;
// SongDownloadFailed(gdId, uniqueId, error)
using SongDownloadFailed = Event<struct SongDownloadFailedTag, int, const std::string&, const std::string&>;
// SongDownloadFinished(indexSource, destination)
using SongDownloadFinished = Event<struct SongDownloadFinishedTag, std::optional<index::IndexSongMetadata*>, Song*>;
// SongDownloadProgress(gdId, uniqueId, progress 0..100)
using SongDownloadProgress = Event<struct SongDownloadProgressTag, int, const std::string&, float>;
// SongError(notifyUser, error)
using SongError = Event<struct SongErrorTag, bool, const std::string&>;
// StartDownload(gdId, uniqueId)
using StartDownload = Event<struct StartDownloadTag, int, const std::string&>;
// FileDownloadProgress(url, progress)
using FileDownloadProgress = Event<struct FileDownloadProgressTag, const std::string&, float>;
}  // namespace event

}  // namespace jukebox
