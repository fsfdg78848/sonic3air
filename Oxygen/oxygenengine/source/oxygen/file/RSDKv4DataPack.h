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
	bool readPath(const std::vector<uint8>& data, std::string_view path, std::vector<uint8>& outData, std::string& outError) const;

	inline size_t getEntryCount() const { return mEntries.size(); }
	inline bool isValid() const { return mValid; }

private:
	std::vector<Entry> mEntries;
	bool mValid = false;
};


// Virtual file provider mounted at "RSDKv4/". The archive remains external to the APK.
class RSDKv4DataPackFileProvider : public rmx::FileProvider
{
public:
	bool open(const std::vector<uint8>& data, std::string& outError);

	bool exists(const std::wstring& path) override;
	bool isFile(const std::wstring& path) override;
	bool getFileSize(const std::wstring& filename, uint64& outFileSize) override;
	bool readFile(const std::wstring& filename, std::vector<uint8>& outData) override;
	InputStream* createInputStream(const std::wstring& filename) override;

private:
	std::vector<uint8> mData;
	RSDKv4DataPackReader mReader;
};


bool mountRSDKv4DataPack(const std::vector<uint8>& data, std::string& outError);
void unmountRSDKv4DataPack();
bool isRSDKv4DataPackMounted();
