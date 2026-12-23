/*
*	Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
*	Copyright (C) 2017-2026 by Eukaryot
*
*	Published under the GNU GPLv3 open source software license, see license.txt
*	or https://www.gnu.org/licenses/gpl-3.0.en.html
*/

#include "sonic3air/pch.h"
#include "sonic3air/scriptimpl/ScriptImplementations.h"
#include "sonic3air/scriptimpl/ModLevelEditor.h"

#include "oxygen/application/video/VideoOut.h"
#include "oxygen/file/RSDKv4DataPack.h"
#include "oxygen/rendering/utils/Kosinski.h"
#include "oxygen/simulation/EmulatorInterface.h"
#include "oxygen/simulation/RuntimeEnvironment.h"

#include <lemon/program/function/FunctionWrapper.h>
#include <lemon/program/Module.h>
#include <lemon/program/ModuleBindingsBuilder.h>
#include <cstring>


namespace s3air
{

	inline EmulatorInterface& getEmulatorInterface()
	{
		return *lemon::Runtime::getActiveEnvironmentSafe<RuntimeEnvironment>().mEmulatorInterface;
	}

	bool makeRSDKVirtualPath(lemon::StringRef filename, std::string& outPath)
	{
		outPath.clear();
		if (!filename.isValid())
			return false;

		const std::string relativePath = filename.getString();
		if (relativePath.empty() || relativePath.front() == '/' ||
			relativePath.find('\\') != std::string::npos ||
			relativePath.find(':') != std::string::npos ||
			relativePath.find("..") != std::string::npos)
			return false;

		outPath = "RSDKv4/" + relativePath;
		return true;
	}

	bool RSDK_isDataPackMounted()
	{
		return isRSDKv4DataPackMounted();
	}

	bool RSDK_hasFile(lemon::StringRef filename)
	{
		std::string path;
		return isRSDKv4DataPackMounted() && FTX::FileSystem.hasInstance() &&
			makeRSDKVirtualPath(filename, path) && FTX::FileSystem->exists(std::string_view(path));
	}

	uint64 RSDK_getFileSize(lemon::StringRef filename)
	{
		std::string path;
		if (!isRSDKv4DataPackMounted() || !FTX::FileSystem.hasInstance() || !makeRSDKVirtualPath(filename, path))
			return 0;
		return FTX::FileSystem->getFileSize(std::string_view(path));
	}

	uint32 RSDK_loadFile(lemon::StringRef filename, uint32 targetAddress, uint32 offset, uint32 maxBytes)
	{
		std::string path;
		if (!isRSDKv4DataPackMounted() || !FTX::FileSystem.hasInstance() || !makeRSDKVirtualPath(filename, path))
			return 0;

		std::vector<uint8> data;
		if (!FTX::FileSystem->readFile(std::string_view(path), data) || offset >= data.size())
			return 0;

		const size_t available = data.size() - offset;
		const size_t bytes = (maxBytes == 0) ? available : std::min<size_t>(available, maxBytes);
		if (bytes == 0 || bytes > 0xffffffffu)
			return 0;

		EmulatorInterface& emulator = getEmulatorInterface();
		if (!emulator.isValidMemoryRegion(targetAddress, (uint32)bytes))
			return 0;
		uint8* destination = emulator.getMemoryPointer(targetAddress, true, (uint32)bytes);
		if (nullptr == destination)
			return 0;

		memcpy(destination, data.data() + offset, bytes);
		return (uint32)bytes;
	}

	bool LevelEditor_open()
	{
		return ModLevelEditor::open();
	}

	void kosinskiDecompress()
	{
		EmulatorInterface& emulatorInterface = getEmulatorInterface();
		uint32& A0 = emulatorInterface.getRegister(EmulatorInterface::Register::A0);
		uint32& A1 = emulatorInterface.getRegister(EmulatorInterface::Register::A1);

		// TODO: The RAM writes here won't trigger watches, though they should
		uint8* initialPointer = emulatorInterface.getMemoryPointer(A1, false, 1);
		uint8* pointer = initialPointer;
		Kosinski::decompress(emulatorInterface, pointer, A0);

		A1 += (uint32)(pointer - initialPointer);
	}

	void writeScrollOffsetsShared(uint32 value)
	{
		EmulatorInterface& emulatorInterface = getEmulatorInterface();
		const int height = VideoOut::instance().getScreenHeight();
		for (int line = 0; line < height; ++line)
		{
			emulatorInterface.writeMemory32(0xffffe000 + line * 4, value);
		}
	}

	void writeScrollOffsets()
	{
		EmulatorInterface& emulatorInterface = getEmulatorInterface();
		const uint16 foregroundX = -(int16)emulatorInterface.readMemory16(0xffffee80);
		const uint16 backgroundX = -(int16)emulatorInterface.readMemory16(0xffffee8c);
		writeScrollOffsetsShared(((uint32)foregroundX << 16) | backgroundX);
	}

	void writeScrollOffsetsFlipped()
	{
		EmulatorInterface& emulatorInterface = getEmulatorInterface();
		const uint16 foregroundX = -(int16)emulatorInterface.readMemory16(0xffffee80);
		const uint16 backgroundX = -(int16)emulatorInterface.readMemory16(0xffffee8c);
		writeScrollOffsetsShared(((uint32)backgroundX << 16) | foregroundX);
	}

	uint32 putNybbles(uint32 input, uint16 count, uint8 value)
	{
		for (uint16 i = 0; i < count; ++i)
		{
			input = (input << 4) | value;
		}
		return input;
	}


	// TEST!
	void decompressKosinskiData(uint32 sourceAddress, uint16 targetInVRAM)
	{
		// Get the decompressed size
		EmulatorInterface& emulatorInterface = getEmulatorInterface();
		uint16 size = emulatorInterface.readMemory16(sourceAddress);
		if (size == 0xa000)
			size = 0x8000;
		uint32 inputAddress = sourceAddress + 2;

		while (size > 0)
		{
			uint8 buffer[0x1000];
			uint8* pointer = buffer;
			Kosinski::decompress(emulatorInterface, pointer, inputAddress);

			const uint16 bytes = std::min<uint16>(size, 0x1000);
			uint8* dst = emulatorInterface.getVRam() + targetInVRAM;
			const uint8* src = buffer;
			for (uint16 i = 0; i < bytes; i += 2)
			{
				dst[0] = src[1];
				dst[1] = src[0];
				src += 2;
				dst += 2;
			}

			if (size < 0x1000)
				break;

			targetInVRAM += 0x1000;
			size -= bytes;
			inputAddress += 8;	// This is needed, but why...?
		}
	}

}



void ScriptImplementations::registerScriptBindings(lemon::Module& module)
{
	lemon::ModuleBindingsBuilder builder(module);

	const BitFlagSet<lemon::Function::Flag> defaultFlags(lemon::Function::Flag::ALLOW_INLINE_EXECUTION);

	builder.addNativeFunction("RSDK.isDataPackMounted", lemon::wrap(&s3air::RSDK_isDataPackMounted), defaultFlags);

	builder.addNativeFunction("RSDK.hasFile", lemon::wrap(&s3air::RSDK_hasFile), defaultFlags)
		.setParameters("filename");

	builder.addNativeFunction("RSDK.getFileSize", lemon::wrap(&s3air::RSDK_getFileSize), defaultFlags)
		.setParameters("filename");

	builder.addNativeFunction("RSDK.loadFile", lemon::wrap(&s3air::RSDK_loadFile), defaultFlags)
		.setParameters("filename", "targetAddress", "offset", "maxBytes");

	builder.addNativeFunction("LevelEditor.open", lemon::wrap(&s3air::LevelEditor_open), defaultFlags);

	builder.addNativeFunction("Kosinski.Decompress", lemon::wrap(&s3air::kosinskiDecompress), defaultFlags);
	builder.addNativeFunction("WriteScrollOffsets", lemon::wrap(&s3air::writeScrollOffsets), defaultFlags);
	builder.addNativeFunction("WriteScrollOffsetsFlipped", lemon::wrap(&s3air::writeScrollOffsetsFlipped), defaultFlags);

	builder.addNativeFunction("putNybbles", lemon::wrap(&s3air::putNybbles), defaultFlags)
		.setParameters("input", "count", "value");

	builder.addNativeFunction("uncompressKosinskiData", lemon::wrap(&s3air::decompressKosinskiData), defaultFlags)
		.setParameters("sourceAddress", "targetInVRAM");
}
