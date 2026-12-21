/*
* Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
* Copyright (C) 2017-2026 by Eukaryot
*
* Published under the GNU GPLv3 open source software license, see license.txt
* or https://www.gnu.org/licenses/gpl-3.0.en.html
*/

#pragma once

#include <rmxbase.h>

#include <array>
#include <string>
#include <string_view>
#include <vector>

// Reader for the RSDKv4 "RSDKvB" data-pack container.
// This class validates the archive table and resolves virtual paths to entries.
// File payload decoding is deliberately kept separate from the container parser.
class RSDKv4DataPackReader
{
public:
	struct Entry
	{
		std::array<uint32, 4> mHash = {};
		uint32 mOffset = 0;
		uint32 mSize = 0;
		bool mEncrypted = false;
	};

public:
	bool open(const std::vector<uint8>& data, std::string& outError);
	bool lookupPath(std::string_view path, Entry& outEntry) const;

	inline size_t getEntryCount() const { return mEntries.size(); }
	inline bool isValid() const { return mValid; }

private:
	std::vector<Entry> mEntries;
	bool mValid = false;
};
