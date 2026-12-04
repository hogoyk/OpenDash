#include "SongObject.h"

SongObject* SongObject::create(int id)
{
	auto song = new SongObject();
	if (!song->init())
	{
		delete song;
		return nullptr;
	}
	song->_songID = id;
	song->autorelease();
	return song;
}
