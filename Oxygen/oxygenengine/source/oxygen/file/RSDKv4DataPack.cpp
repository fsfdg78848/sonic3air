/*
* Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
* Copyright (C) 2017-2026 by Eukaryot
*
* Published under the GNU GPLv3 open source software license, see license.txt
* or https://www.gnu.org/licenses/gpl-3.0.en.html
*/

#include "oxygen/pch.h"
#include "oxygen/file/RSDKv4DataPack.h"
#include "oxygen/helper/Utils.h"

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

	static void calculateMD5(const uint8* data, size_t length, std::array<uint32, 4>& outHash)
	{
		const uint32 lengthBits = (uint32)length * 8;
		size_t paddedLengthBits = (size_t)lengthBits + 1;
		while ((paddedLengthBits % 512) != 448)
			++paddedLengthBits;
		const size_t paddedLength = paddedLengthBits / 8;

		// The MD5 round processes a full 64-byte block, including bytes beyond the length field.
		std::vector<uint8> stream(paddedLength + 64, 0);
		if (length > 0)
			memcpy(stream.data(), data, length);
		stream[length] = 0x80;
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

	static void calculatePathHash(std::string_view path, std::array<uint32, 4>& outHash)
	{
		std::string normalized(path);
		for (char& c : normalized)
		{
			if (c >= 'A' && c <= 'Z')
				c = (char)(c + ('a' - 'A'));
		}
		calculateMD5(reinterpret_cast<const uint8*>(normalized.data()), normalized.size(), outHash);
	}

	static void generateEncryptionKeys(uint32 fileSize, std::array<uint8, 16>& keyA, std::array<uint8, 16>& keyB)
	{
		const std::string first = std::to_string(fileSize);
		const std::string second = std::to_string((fileSize >> 1) + 1);
		std::array<uint32, 4> hash = {};
		calculateMD5(reinterpret_cast<const uint8*>(first.data()), first.size(), hash);
		for (int i = 0; i < 4; ++i)
			for (int j = 0; j < 4; ++j)
				keyA[i * 4 + j] = (uint8)(hash[i] >> (8 * (j ^ 3)));

		calculateMD5(reinterpret_cast<const uint8*>(second.data()), second.size(), hash);
		for (int i = 0; i < 4; ++i)
			for (int j = 0; j < 4; ++j)
				keyB[i * 4 + j] = (uint8)(hash[i] >> (8 * (j ^ 3)));
	}

	static uint32 mulUnsignedHigh(uint32 a, uint32 b)
	{
		return (uint32)(((uint64)a * (uint64)b) >> 32);
	}

	static void decryptFile(const uint8* source, size_t size, std::vector<uint8>& outData)
	{
		std::array<uint8, 16> keyA = {};
		std::array<uint8, 16> keyB = {};
		generateEncryptionKeys((uint32)size, keyA, keyB);

		int stringPosA = 0;
		int stringPosB = 8;
		int stringNo = ((uint32)size & 0x1fc) >> 2;
		int nybbleSwap = 0;
		outData.resize(size);

		for (size_t i = 0; i < size; ++i)
		{
			uint8 value = (uint8)(keyB[stringPosB] ^ stringNo ^ source[i]);
			if (nybbleSwap != 0)
				value = (uint8)(((value << 4) + (value >> 4)) & 0xff);
			value ^= keyA[stringPosA];
			outData[i] = value;

			++stringPosA;
			++stringPosB;
			if (stringPosA <= 0x0f)
			{
				if (stringPosB > 0x0c)
				{
					stringPosB = 0;
					nybbleSwap ^= 0x01;
				}
			}
			else if (stringPosB <= 0x08)
			{
				stringPosA = 0;
				nybbleSwap ^= 0x01;
			}
			else
			{
				stringNo += 2;
				stringNo &= 0x7f;
				const uint32 key1 = mulUnsignedHigh(0xaaaaaaabu, (uint32)stringNo);
				const uint32 key2 = mulUnsignedHigh(0x24924925u, (uint32)stringNo);
				const uint32 temp1 = key2 + ((uint32)stringNo - key2) / 2;
				const uint32 temp2 = (key1 / 8) * 3;

				if (nybbleSwap != 0)
				{
					nybbleSwap = 0;
					stringPosA = stringNo - (temp1 / 4) * 7;
					stringPosB = stringNo - temp2 * 4 + 2;
				}
				else
				{
					nybbleSwap = 1;
					stringPosB = stringNo - (temp1 / 4) * 7;
					stringPosA = stringNo - temp2 * 4 + 3;
				}
			}
		}
	}

	static RSDKv4DataPackFileProvider* gRSDKv4Provider = nullptr;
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

	std::array<uint32, 4> hash = {};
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


bool RSDKv4DataPackReader::readPath(const std::vector<uint8>& data, std::string_view path, std::vector<uint8>& outData, std::string& outError) const
{
	outData.clear();
	outError.clear();

	Entry entry;
	if (!lookupPath(path, entry))
	{
		outError = "RSDKv4 asset path was not found";
		return false;
	}

	if ((size_t)entry.mOffset > data.size() || (size_t)entry.mSize > data.size() - (size_t)entry.mOffset)
	{
		outError = "RSDKv4 asset entry is outside the imported archive";
		return false;
	}

	const uint8* source = data.data() + entry.mOffset;
	if (entry.mEncrypted)
		decryptFile(source, entry.mSize, outData);
	else
	{
		outData.resize(entry.mSize);
		if (entry.mSize > 0)
			memcpy(outData.data(), source, entry.mSize);
	}
	return true;
}


bool RSDKv4DataPackFileProvider::open(std::vector<uint8> data, std::string& outError)
{
	if (!mReader.open(data, outError))
		return false;
	mData = std::move(data);
	return true;
}


bool RSDKv4DataPackFileProvider::exists(const std::wstring& path)
{
	RSDKv4DataPackReader::Entry entry;
	return mReader.lookupPath(WString(path).toStdString(), entry);
}

bool RSDKv4DataPackFileProvider::isFile(const std::wstring& path)
{
	return exists(path);
}

bool RSDKv4DataPackFileProvider::getFileSize(const std::wstring& filename, uint64& outFileSize)
{
	RSDKv4DataPackReader::Entry entry;
	if (!mReader.lookupPath(WString(filename).toStdString(), entry))
		return false;
	outFileSize = entry.mSize;
	return true;
}

bool RSDKv4DataPackFileProvider::readFile(const std::wstring& filename, std::vector<uint8>& outData)
{
	std::string error;
	return mReader.readPath(mData, WString(filename).toStdString(), outData, error);
}

InputStream* RSDKv4DataPackFileProvider::createInputStream(const std::wstring& filename)
{
	std::vector<uint8> content;
	std::string error;
	if (!mReader.readPath(mData, WString(filename).toStdString(), content, error))
		return nullptr;

	uint8* buffer = new uint8[content.empty() ? 1 : content.size()];
	if (!content.empty())
		memcpy(buffer, content.data(), content.size());
	return new MemInputStream(buffer, content.size(), true);
}


bool mountRSDKv4DataPack(std::vector<uint8> data, std::string& outError)
{
	std::unique_ptr<RSDKv4DataPackFileProvider> provider(new RSDKv4DataPackFileProvider());
	if (!provider->open(std::move(data), outError))
		return false;

	if (!FTX::FileSystem.hasInstance())
	{
		outError = "S3AIR file system is not initialized";
		return false;
	}

	delete gRSDKv4Provider;
	gRSDKv4Provider = provider.release();
	FTX::FileSystem->addMountPoint(*gRSDKv4Provider, L"RSDKv4/", L"", 0x200);
	return true;
}


void unmountRSDKv4DataPack()
{
	delete gRSDKv4Provider;
	gRSDKv4Provider = nullptr;
}


bool isRSDKv4DataPackMounted()
{
	return nullptr != gRSDKv4Provider;
}
