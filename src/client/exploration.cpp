#include "exploration.h"
#include "filesys.h"
#include "porting.h"
#include "log.h"
#include "util/sha1.h"
#include "util/hex.h"
#include <sqlite3.h>

Exploration::~Exploration()
{
	sqlite3_finalize(put);
	sqlite3_finalize(erase);
	sqlite3_close(db);
}

bool Exploration::open(const std::string &identity, std::set<v3s16> &detected)
{
	SHA1 hash;
	hash.addBytes(identity.data(), identity.size());
	unsigned char *digest = hash.getDigest();
	std::string directory = porting::path_user + DIR_DELIM "chainsawfire-atlas";
	std::string path = directory + DIR_DELIM + hex_encode((char *)digest, 20) + ".sqlite";
	free(digest);
	if (!fs::CreateAllDirs(directory) || sqlite3_open(path.c_str(), &db) != SQLITE_OK)
		return false;
	sqlite3_busy_timeout(db, 100);
	const char *schema = "CREATE TABLE IF NOT EXISTS marks(k INTEGER,x INTEGER,y INTEGER,z INTEGER,"
		"color INTEGER,PRIMARY KEY(k,x,y,z));"
		"CREATE UNIQUE INDEX IF NOT EXISTS last_death ON marks(k) WHERE k=2;";
	if (sqlite3_exec(db, schema, nullptr, nullptr, nullptr) != SQLITE_OK ||
			sqlite3_prepare_v2(db, "INSERT OR REPLACE INTO marks VALUES(?,?,?,?,?)", -1, &put, nullptr) != SQLITE_OK ||
			sqlite3_prepare_v2(db, "DELETE FROM marks WHERE k=? AND x=? AND y=? AND z=?", -1, &erase, nullptr) != SQLITE_OK)
		return false;
	sqlite3_stmt *query = nullptr;
	if (sqlite3_prepare_v2(db, "SELECT k,x,y,z,color FROM marks", -1, &query, nullptr) != SQLITE_OK)
		return false;
	int rc;
	while ((rc = sqlite3_step(query)) == SQLITE_ROW) {
		v3s16 pos(sqlite3_column_int(query,1), sqlite3_column_int(query,2), sqlite3_column_int(query,3));
		const auto kind = (Kind)sqlite3_column_int(query,0);
		if (kind == DETECTED_CHEST)
			detected.insert(pos);
		else
			apply(kind, pos, sqlite3_column_int64(query,4), false);
	}
	sqlite3_finalize(query);
	return rc == SQLITE_DONE;
}

void Exploration::apply(Kind kind, v3s16 pos, u32 color, bool remove)
{
	if (kind == TILE)
		tiles[pos] = color;
	else if (kind == DEATH) {
		death = pos;
		has_death = true;
	} else if (kind == CHEST) {
		if (remove)
			chests.erase(pos);
		else
			chests.insert(pos);
	}
}

bool Exploration::change(Kind kind, v3s16 pos, u32 color, bool remove)
{
	sqlite3_stmt *stmt = remove ? erase : put;
	if (!stmt)
		return false;
	sqlite3_bind_int(stmt, 1, kind);
	sqlite3_bind_int(stmt, 2, pos.X);
	sqlite3_bind_int(stmt, 3, pos.Y);
	sqlite3_bind_int(stmt, 4, pos.Z);
	if (!remove)
		sqlite3_bind_int64(stmt, 5, color);
	bool ok = sqlite3_step(stmt) == SQLITE_DONE;
	sqlite3_reset(stmt);
	if (ok)
		apply(kind, pos, color, remove);
	return ok;
}

bool Exploration::saveTiles(const std::map<v3s16,u32> &changes)
{
	if (!put || sqlite3_exec(db, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr) != SQLITE_OK)
		return false;
	for (const auto &tile : changes) {
		sqlite3_bind_int(put, 1, TILE);
		sqlite3_bind_int(put, 2, tile.first.X);
		sqlite3_bind_int(put, 3, 0);
		sqlite3_bind_int(put, 4, tile.first.Z);
		sqlite3_bind_int64(put, 5, tile.second);
		int rc = sqlite3_step(put);
		sqlite3_reset(put);
		if (rc != SQLITE_DONE) {
			sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
			return false;
		}
	}
	if (sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr) != SQLITE_OK) {
		sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
		return false;
	}
	for (const auto &tile : changes)
		tiles[tile.first] = tile.second;
	return true;
}

bool Exploration::saveDetectedChests(const std::map<v3s16, bool> &changes)
{
	if (!put || sqlite3_exec(db, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr) != SQLITE_OK)
		return false;
	for (const auto &entry : changes) {
		if (!change(DETECTED_CHEST, entry.first, 0, !entry.second)) {
			sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
			return false;
		}
	}
	if (sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr) == SQLITE_OK)
		return true;
	sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
	return false;
}
