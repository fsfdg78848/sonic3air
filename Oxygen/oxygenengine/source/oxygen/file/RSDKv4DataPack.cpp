/*
* Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
* Copyright (C) 2017-2026 by Eukaryot
*
* Published under the GNU GPLv3 open source software license, see license.txt
* or https://www.gnu.org/licenses/gpl-3.0.en.html
*/

#include "oxygen/pch.h"
#include "oxygen/file/RSDKv4DataPack.h"

#include <cstring>


namespace
{
	static const uint32 MD5_K[64] =
	{
		0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
		0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
		0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
		0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
		0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
		0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
		0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
		0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391
	};

	static const uint32 MD5_S[64] =
	{
		7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
		5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
		4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
		6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21
	};

	static uint32 rotateLeft(uint32 value, uint32 amount)
	{
		return (value << amount) | (value >> (32 - amount));
	}

	static uint32 readLE32(const uint8* data)
	{
		return (uint32)data[0] | ((uint32)data[1] << 8) | ((uint32)data[2] << 16) | ((uint32)data[3] << 24);
	}

	static void calculatePathHash(std::string_view path, std::array<uint32, 4>& outHash)
	{
		std::string normalized(path);
		for (char& c : normalized)
		{
			if (c >= 'A' && c <= 'Z')
				c = (char)(c + ('a' - 'A'));
		}

		const uint32 lengthBits = (uint32)normalized.size() * 8;
		size_t paddedLengthBits = (size_t)lengthBits + 1;
		while ((paddedLengthBits % 512) != 448)
			++paddedLengthBits;
		const size_t paddedLength = paddedLengthBits / 8;

		std::vector<uint8> stream(paddedLength + 4, 0);
		if (!normalized.empty())
			memcpy(stream.data(), normalized.data(), normalized.size());
		stream[normalized.size()] = 0x80;
		for (int p = 0; p < 4; ++p)
			stream[paddedLength + p] = (uint8)(lengthBits >> (8 * p));

		outHash = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 };
		for (size_t block = 0; block < paddedLength; block += 64)
		{
			uint32 a = outHash[0];
			uint32 b = outHash[1];
			uint32 c = outHash[2];
			uint32 d = outHash[3];

			for (uint32 i = 0; i < 64; ++i)
			{
				uint32 result = 0;
				uint32 index = 0;
				if (i < 16)
				{
					result = (b & c) | ((~b) & d);
					index = i;
				}
				else if (i < 32)
				{
					result = (d & b) | ((~d) & c);
					index = ((5 * i) + 1) % 16;
				}
				else if (i < 48)
				{
					result = b ^ c ^ d;
					index = ((3 * i) + 5) % 16;
				}
				else
				{
					result = c ^ (b | (~d));
					index = (7 * i) % 16;
				}

				const size_t wordOffset = block + (index * 4);
				const uint32 word = (uint32)stream[wordOffset] |
					((uint32)stream[wordOffset + 1] << 8) |
					((uint32)stream[wordOffset + 2] << 16) |
					((uint32)stream[wordOffset + 3] << 24);
				const uint32 previousD = d;
				d = c;
				c = b;
				b += rotateLeft(a + result + MD5_K[i] + word, MD5_S[i]);
				a = previousD;
			}

			outHash[0] += a;
			outHash[1] += b;
			outHash[2] += c;
			outHash[3] += d;
		}
	}
}


bool RSDKv4DataPackReader::open(const std::vector<uint8>& data, std::string& outError)
{
	mEntries.clear();
	mValid = false;
	outError.clear();

	static const uint8 SIGNATURE[6] = { 'R', 'S', 'D', 'K', 'v', 'B' };
	if (data.size() < 8 || memcmp(data.data(), SIGNATURE, sizeof(SIGNATURE)) != 0)
	{
		outError = "Invalid RSDKv4 signature (expected RSDKvB)";
		return false;
	}

	const uint32 entryCount = (uint32)data[6] | ((uint32)data[7] << 8);
	if (entryCount == 0 || entryCount > 0x1000)
	{
		outError = "Invalid RSDKv4 entry count";
		return false;
	}

	const size_t tableSize = (size_t)entryCount * 24;
	const size_t dataStart = 8 + tableSize;
	if (dataStart > data.size())
	{
		outError = "Truncated RSDKv4 file table";
		return false;
	}

	mEntries.reserve(entryCount);
	for (uint32 i = 0; i < entryCount; ++i)
	{
		const size_t pos = 8 + (size_t)i * 24;
		Entry entry;
		for (size_t h = 0; h < 4; ++h)
		{
			const size_t hashPos = pos + h * 4;
			entry.mHash[h] = ((uint32)data[hashPos] << 24) |
				((uint32)data[hashPos + 1] << 16) |
				((uint32)data[hashPos + 2] << 8) |
				(uint32)data[hashPos + 3];
		}

		entry.mOffset = readLE32(&data[pos + 16]);
		const uint32 packedSize = readLE32(&data[pos + 20]);
		entry.mEncrypted = (packedSize & 0x80000000u) != 0;
		entry.mSize = packedSize & 0x7fffffffu;

		if ((size_t)entry.mOffset < dataStart || (size_t)entry.mOffset > data.size() ||
			(size_t)entry.mSize > data.size() - (size_t)entry.mOffset)
		{
			outError = "RSDKv4 entry points outside the data pack";
			mEntries.clear();
			return false;
		}

		mEntries.push_back(entry);
	}

	mValid = true;
	return true;
}


bool RSDKv4DataPackReader::lookupPath(std::string_view path, Entry& outEntry) const
{
	if (!mValid || path.empty())
		return false;

	std::array<uint32, 4> hash;
	calculatePathHash(path, hash);
	for (const Entry& entry : mEntries)
	{
		if (entry.mHash == hash)
		{
			outEntry = entry;
			return true;
		}
	}
	return false;
}
