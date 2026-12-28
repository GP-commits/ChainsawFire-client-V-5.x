#pragma once
#include "irr_v3d.h"
#include <map>
#include <set>
#include <string>

struct sqlite3;
struct sqlite3_stmt;

// Each account/world has its own database. Only changed entries are written.
class Exploration {
public:
	enum Kind { TILE, CHEST, DEATH, DETECTED_CHEST };
	~Exploration();
	bool open(const std::string &identity, std::set<v3s16> &detected);
	bool saveDetectedChests(const std::map<v3s16, bool> &changes);
	bool change(Kind kind, v3s16 pos, u32 color = 0, bool remove = false);
	bool saveTiles(const std::map<v3s16,u32> &changes);
	std::map<v3s16, u32> tiles;
	std::set<v3s16> chests;
	bool has_death = false;
	v3s16 death;
private:
	void apply(Kind kind, v3s16 pos, u32 color, bool remove);
	sqlite3 *db = nullptr;
	sqlite3_stmt *put = nullptr;
	sqlite3_stmt *erase = nullptr;
};
