/*
*	Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
*	Copyright (C) 2017-2026 by Eukaryot
*
*	Published under the GNU GPLv3 open source software license, see license.txt
*	or https://www.gnu.org/licenses/gpl-3.0.en.html
*/

#include "sonic3air/pch.h"
#include "sonic3air/menu/MainMenu.h"
#include "sonic3air/menu/GameApp.h"
#include "sonic3air/menu/MenuBackground.h"
#include "sonic3air/menu/SharedResources.h"
#include "sonic3air/audio/AudioOut.h"
#include "sonic3air/data/SharedDatabase.h"
#include "sonic3air/ConfigurationImpl.h"
#include "sonic3air/Game.h"
#include "sonic3air/version.inc"

#include "oxygen/application/Application.h"
#include "oxygen/application/gameview/GameView.h"
#include "oxygen/application/input/InputManager.h"
#include "oxygen/engine/EngineMain.h"
#include "oxygen/engine/modding/ModManager.h"
#include "oxygen/helper/Utils.h"
#include "oxygen/helper/FileHelper.h"
#include <array>
#include <cstring>
#include <utility>
#include "oxygen/file/RSDKv4DataPack.h"

#if defined(PLATFORM_ANDROID)
	#include "oxygen/platform/android/AndroidJavaInterface.h"
#endif


namespace mainmenu
{
	enum Entry
	{
		NORMAL_GAME	= 0x01,
		ACT_SELECT	= 0x02,
		TIME_ATTACK	= 0x03,
		OPTIONS		= 0x10,
		EXTRAS		= 0x11,
		MODS		= 0x12,
		IMPORT_RSDK_DATA = 0x13,
		EXIT		= 0xff
	};
}



#if defined(PLATFORM_ANDROID)
namespace
{
	bool readGifSubBlocks(const std::vector<uint8>& data, size_t& position, std::vector<uint8>& output)
	{
		while (position < data.size())
		{
			const uint8 blockSize = data[position++];
			if (blockSize == 0)
				return true;
			if (position + blockSize > data.size() || output.size() + blockSize > 32 * 1024 * 1024)
				return false;
			output.insert(output.end(), data.begin() + position, data.begin() + position + blockSize);
			position += blockSize;
		}
		return false;
	}

	bool decodeGifLZW(const std::vector<uint8>& compressed, int minimumCodeSize, size_t expectedPixels, std::vector<uint8>& pixels)
	{
		if (minimumCodeSize < 2 || minimumCodeSize > 8 || expectedPixels == 0 || expectedPixels > 16 * 1024 * 1024)
			return false;

		const int clearCode = 1 << minimumCodeSize;
		const int endCode = clearCode + 1;
		std::array<uint16, 4096> prefix = {};
		std::array<uint8, 4096> suffix = {};
		std::array<uint8, 4097> stack = {};
		for (int i = 0; i < clearCode; ++i)
			suffix[i] = (uint8)i;

		int codeSize = minimumCodeSize + 1;
		int nextCode = endCode + 1;
		int oldCode = -1;
		uint8 firstCharacter = 0;
		size_t bitPosition = 0;
		pixels.clear();
		pixels.reserve(expectedPixels);

		auto readCode = [&]() -> int
		{
			if (bitPosition + (size_t)codeSize > compressed.size() * 8)
				return -1;
			int code = 0;
			for (int bit = 0; bit < codeSize; ++bit)
			{
				const size_t sourceBit = bitPosition + bit;
				code |= ((compressed[sourceBit >> 3] >> (sourceBit & 7)) & 1) << bit;
			}
			bitPosition += codeSize;
			return code;
		};

		while (true)
		{
			const int code = readCode();
			if (code < 0)
				return false;
			if (code == clearCode)
			{
				codeSize = minimumCodeSize + 1;
				nextCode = endCode + 1;
				oldCode = -1;
				continue;
			}
			if (code == endCode)
				break;

			if (oldCode < 0)
			{
				if (code >= clearCode)
					return false;
				pixels.push_back(suffix[code]);
				firstCharacter = suffix[code];
				oldCode = code;
				if (pixels.size() > expectedPixels)
					return false;
				continue;
			}

			const int inputCode = code;
			size_t stackSize = 0;
			int currentCode = code;
			if (code == nextCode)
			{
				stack[stackSize++] = firstCharacter;
				currentCode = oldCode;
			}
			else if (code > nextCode)
			{
				return false;
			}

			while (currentCode >= clearCode)
			{
				if (currentCode < endCode + 1 || currentCode >= nextCode || stackSize >= stack.size())
					return false;
				stack[stackSize++] = suffix[currentCode];
				currentCode = prefix[currentCode];
			}
			if (currentCode < 0 || currentCode >= clearCode || stackSize >= stack.size())
				return false;

			firstCharacter = suffix[currentCode];
			stack[stackSize++] = firstCharacter;
			while (stackSize > 0)
			{
				pixels.push_back(stack[--stackSize]);
				if (pixels.size() > expectedPixels)
					return false;
			}

			if (nextCode < 4096)
			{
				prefix[nextCode] = (uint16)oldCode;
				suffix[nextCode] = firstCharacter;
				++nextCode;
				if (nextCode == (1 << codeSize) && codeSize < 12)
					++codeSize;
			}
			oldCode = inputCode;
		}
		return pixels.size() == expectedPixels;
	}

	bool decodeRSDKv4Gif(Bitmap& bitmap, const std::vector<uint8>& data)
	{
		if (data.size() < 13 || (memcmp(data.data(), "GIF87a", 6) != 0 && memcmp(data.data(), "GIF89a", 6) != 0))
			return false;

		auto readLE16 = [&](size_t position) -> uint16
		{
			return (uint16)data[position] | ((uint16)data[position + 1] << 8);
		};

		const int canvasWidth = readLE16(6);
		const int canvasHeight = readLE16(8);
		if (canvasWidth <= 0 || canvasHeight <= 0 || canvasWidth > 4096 || canvasHeight > 4096 ||
			(size_t)canvasWidth * canvasHeight > 16 * 1024 * 1024)
			return false;

		size_t position = 13;
		const uint8 screenFlags = data[10];
		std::vector<uint32> globalPalette;
		if ((screenFlags & 0x80) != 0)
		{
			const size_t colorCount = (size_t)1 << ((screenFlags & 0x07) + 1);
			if (position + colorCount * 3 > data.size())
				return false;
			globalPalette.resize(colorCount);
			for (size_t i = 0; i < colorCount; ++i)
			{
				const uint8 red = data[position++];
				const uint8 green = data[position++];
				const uint8 blue = data[position++];
				globalPalette[i] = 0xff000000u | ((uint32)blue << 16) | ((uint32)green << 8) | red;
			}
		}

		bool transparent = false;
		uint8 transparentIndex = 0;
		while (position < data.size())
		{
			const uint8 marker = data[position++];
			if (marker == 0x3b)
				return false;
			if (marker == 0x21)
			{
				if (position >= data.size())
					return false;
				const uint8 extensionLabel = data[position++];
				if (extensionLabel == 0xf9)
				{
					if (position >= data.size())
						return false;
					const uint8 blockSize = data[position++];
					if (position + blockSize >= data.size())
						return false;
					if (blockSize >= 4)
					{
						transparent = (data[position] & 0x01) != 0;
						transparentIndex = data[position + 3];
					}
					position += blockSize;
					if (data[position++] != 0)
						return false;
				}
				else
				{
					std::vector<uint8> ignored;
					if (!readGifSubBlocks(data, position, ignored))
						return false;
				}
				continue;
			}
			if (marker != 0x2c || position + 9 > data.size())
				return false;

			const int imageLeft = readLE16(position);
			const int imageTop = readLE16(position + 2);
			const int imageWidth = readLE16(position + 4);
			const int imageHeight = readLE16(position + 6);
			const uint8 imageFlags = data[position + 8];
			position += 9;
			if (imageWidth <= 0 || imageHeight <= 0 || imageLeft + imageWidth > canvasWidth || imageTop + imageHeight > canvasHeight ||
				(size_t)imageWidth * imageHeight > 16 * 1024 * 1024)
				return false;

			std::vector<uint32> palette = globalPalette;
			if ((imageFlags & 0x80) != 0)
			{
				const size_t colorCount = (size_t)1 << ((imageFlags & 0x07) + 1);
				if (position + colorCount * 3 > data.size())
					return false;
				palette.resize(colorCount);
				for (size_t i = 0; i < colorCount; ++i)
				{
					const uint8 red = data[position++];
					const uint8 green = data[position++];
					const uint8 blue = data[position++];
					palette[i] = 0xff000000u | ((uint32)blue << 16) | ((uint32)green << 8) | red;
				}
			}
			if (palette.empty() || position >= data.size())
				return false;

			const int minimumCodeSize = data[position++];
			std::vector<uint8> compressed;
			if (!readGifSubBlocks(data, position, compressed))
				return false;

			std::vector<uint8> indices;
			const size_t pixelCount = (size_t)imageWidth * imageHeight;
			if (!decodeGifLZW(compressed, minimumCodeSize, pixelCount, indices))
				return false;

			bitmap.create(canvasWidth, canvasHeight, 0);
			size_t pixelIndex = 0;
			auto copyRow = [&](int targetRow) -> bool
			{
				for (int x = 0; x < imageWidth; ++x)
				{
					const uint8 colorIndex = indices[pixelIndex++];
					if (colorIndex >= palette.size())
						return false;
					if (!transparent || colorIndex != transparentIndex)
						bitmap.setPixel(imageLeft + x, imageTop + targetRow, palette[colorIndex]);
				}
				return true;
			};

			if ((imageFlags & 0x40) != 0)
			{
				const int starts[4] = { 0, 4, 2, 1 };
				const int steps[4] = { 8, 8, 4, 2 };
				for (int pass = 0; pass < 4; ++pass)
				{
					for (int y = starts[pass]; y < imageHeight; y += steps[pass])
					{
						if (!copyRow(y))
							return false;
					}
				}
			}
			else
			{
				for (int y = 0; y < imageHeight; ++y)
				{
					if (!copyRow(y))
						return false;
				}
			}
			return pixelIndex == pixelCount;
		}

		return false;
	}

	bool loadRSDKv4GifTexture(DrawerTexture& texture, const std::wstring& path)
	{
		std::vector<uint8> content;
		if (!FTX::FileSystem->readFile(path, content) || content.empty())
			return false;

		Bitmap bitmap;
		if (!decodeRSDKv4Gif(bitmap, content))
			return false;
		texture.accessBitmap().swap(bitmap);
		texture.bitmapUpdated();
		return true;
	}
}
#endif

MainMenu::MainMenu(MenuBackground& menuBackground) :
	mMenuBackground(&menuBackground)
{
	// Build up menu structure
	{
		mMenuEntries.reserve(7);
		mMenuEntries.addEntry("START GAME", mainmenu::NORMAL_GAME);
		mMenuEntries.addEntry("STAGE SELECT", mainmenu::ACT_SELECT);
		mMenuEntries.addEntry("TIME ATTACK", mainmenu::TIME_ATTACK);
		mMenuEntries.addEntry("HELP & OPTIONS", mainmenu::OPTIONS);
		mMenuEntries.addEntry("EXTRAS",		 mainmenu::EXTRAS);
		mMenuEntries.addEntry("MODS",		 mainmenu::MODS);

	#if defined(PLATFORM_ANDROID)
		mMenuEntries.addEntry("IMPORT RSDKv4 DATA", mainmenu::IMPORT_RSDK_DATA);
	#endif

	#if !defined(PLATFORM_ANDROID) && !defined(PLATFORM_IOS) && !defined(PLATFORM_WEB)
		mMenuEntries.addEntry("EXIT",		 mainmenu::EXIT);
	#endif
	}

	// Set defaults
	mMenuEntries.mSelectedEntryIndex = 0;
}

MainMenu::~MainMenu()
{
}

GameMenuBase::BaseState MainMenu::getBaseState() const
{
	switch (mState)
	{
		case State::APPEAR:				 return BaseState::FADE_IN;
		case State::SHOW:				 return BaseState::SHOW;
		case State::FADE_TO_TITLESCREEN: return BaseState::FADE_OUT;
		case State::FADE_TO_DATASELECT:	 return BaseState::FADE_OUT;
		case State::FADE_TO_SUBMENU:	 return BaseState::FADE_OUT;
		default:						 return BaseState::INACTIVE;
	}
}

void MainMenu::setBaseState(BaseState baseState)
{
	switch (baseState)
	{
		case BaseState::INACTIVE: mState = State::INACTIVE;  break;
		case BaseState::FADE_IN:  mState = State::APPEAR;  break;
		case BaseState::SHOW:	  mState = State::SHOW;  break;
		case BaseState::FADE_OUT: mState = State::FADE_TO_EXIT;  break;
	}
}

void MainMenu::onFadeIn()
{
	mState = State::APPEAR;

	mMenuBackground->showPreview(false);
	mMenuBackground->startTransition(MenuBackground::Target::SPLIT);

	AudioOut::instance().stopSoundContext(AudioOut::CONTEXT_INGAME + AudioOut::CONTEXT_MUSIC);

	// Play "Data Select" music inside this menu
	AudioOut::instance().setMenuMusic(0x2f);

	for (size_t i = 0; i < mMenuEntries.size(); ++i)
	{
		mMenuEntries[i].mAnimation.mVisibility = ((int)i == mMenuEntries.mSelectedEntryIndex) ? 1.0f : 0.0f;
	}

	// Check for unlocked secrets (needed when new game versions added secrets or reduced requirements)
	Game::instance().checkForUnlockedSecrets(true);
}

bool MainMenu::canBeRemoved()
{
	return (mState == State::INACTIVE && mVisibility <= 0.0f);
}

void MainMenu::initialize()
{
}

void MainMenu::deinitialize()
{
}

void MainMenu::keyboard(const rmx::KeyboardEvent& ev)
{
}

void MainMenu::update(float timeElapsed)
{
	GameMenuBase::update(timeElapsed);

#if defined(PLATFORM_ANDROID)
	updateRSDKDataImport();
#endif

	mMenuAnimationTime += std::max(timeElapsed, 0.0f);
	if (mMenuAnimationTime >= 100.0f)
		mMenuAnimationTime -= 100.0f;

	// Don't react to input during transitions
	if (mState == State::SHOW)
	{
		// Update menu entries
		const GameMenuEntries::UpdateResult result = mMenuEntries.update();
		if (result != GameMenuEntries::UpdateResult::NONE)
		{
			playMenuSound(0x5b);
		}

		if (!FTX::keyState(SDLK_LALT) && !FTX::keyState(SDLK_RALT))
		{
			const InputManager::ControllerScheme& keys = InputManager::instance().getController(0);
			const uint32 selectedData = mMenuEntries.selected().mData;

			if (keys.Start.justPressed() || keys.A.justPressed() || keys.X.justPressed())
			{
				switch (selectedData)
				{
					case mainmenu::NORMAL_GAME:
						triggerStartNormalGame();
						break;

					case mainmenu::ACT_SELECT:
						triggerStartActSelect();
						break;

					case mainmenu::TIME_ATTACK:
						openTimeAttack();
						break;

					case mainmenu::OPTIONS:
						openOptions();
						break;

					case mainmenu::EXTRAS:
						openExtras();
						break;

					case mainmenu::MODS:
						openMods();
						break;

				#if defined(PLATFORM_ANDROID)
					case mainmenu::IMPORT_RSDK_DATA:
						importRSDKDataPack();
						break;
				#endif

					case mainmenu::EXIT:
						exitGame();
						break;
				}
			}
			else if (keys.B.justPressed() || keys.Back.justPressed())
			{
				mState = State::FADE_TO_TITLESCREEN;
				GameApp::instance().getGameView().startFadingOut();
			}
		}
	}

	// Update animation
	{
		const float maxStep = timeElapsed * 10.0f;
		for (size_t i = 0; i < mMenuEntries.size(); ++i)
		{
			const float target = ((int)i == mMenuEntries.mSelectedEntryIndex) ? 1.0f : 0.0f;
			mMenuEntries[i].mAnimation.mVisibility += clamp(target - mMenuEntries[i].mAnimation.mVisibility, -maxStep, maxStep);
		}
	}

	if (mState == State::APPEAR)
	{
		if (updateFadeIn(timeElapsed * 4.0f))
		{
			mState = State::SHOW;
		}
	}
	else if (mState > State::SHOW)
	{
		if (updateFadeOut(timeElapsed * 4.0f))
		{
			switch (mState)
			{
				case State::FADE_TO_TITLESCREEN:
					mMenuBackground->setGameStartedMenu();
					GameApp::instance().openTitleScreen();
					break;

				case State::FADE_TO_DATASELECT:
					startNormalGame();
					break;

				case State::FADE_TO_ACTSELECT:
					openActSelectMenu();
					break;

				case State::FADE_TO_EXIT:
					FTX::System->quit();
					break;

				default:
					break;
			}
			mState = State::INACTIVE;
		}
	}
}

void MainMenu::render()
{
	GuiBase::render();

	Drawer& drawer = EngineMain::instance().getDrawer();
	const float visibility = saturate(mVisibility);
	const float pulse = 0.5f + 0.5f * std::sin(mMenuAnimationTime * 5.0f);

	// Prefer the original Sonic 1 RSDKv4 title artwork when an external Data.rsdk is mounted.
	// S3AIR continues to own the menu state and all existing menu actions.
#if defined(PLATFORM_ANDROID)
	bool usingRSDKv4Title = false;
	if (isRSDKv4DataPackMounted() && !mRSDKv4TitleTextureAttempted)
	{
		mRSDKv4TitleTextureAttempted = true;
		mRSDKv4TitleTextureLoaded = loadRSDKv4GifTexture(mRSDKv4TitleTexture, L"RSDKv4/Data/Sprites/Title/Title.gif");
		mRSDKImportMessage = mRSDKv4TitleTextureLoaded ? "RSDKv4 TITLE ART READY" : "RSDKv4 TITLE ART NOT FOUND";
	}
	usingRSDKv4Title = mRSDKv4TitleTextureLoaded;
	if (usingRSDKv4Title)
	{
		drawer.drawRect(Recti(0, 0, 400, 224), Color(0.015f, 0.025f, 0.085f, visibility));
		drawer.drawRect(Recti(55, 98, 284, 98), Color(0.0f, 0.0f, 0.0f, 0.46f * visibility));
		drawer.drawRect(Recti(55, 96, 284, 98), Color(0.02f, 0.09f, 0.22f, 0.91f * visibility));
		drawer.drawRect(Recti(55, 96, 284, 2), Color(0.88f, 0.72f, 0.22f, visibility));
		drawer.drawRect(Recti(55, 192, 284, 2), Color(0.88f, 0.72f, 0.22f, visibility));
		drawer.drawRect(Recti(55, 96, 2, 98), Color(0.88f, 0.72f, 0.22f, visibility));
		drawer.drawRect(Recti(337, 96, 2, 98), Color(0.88f, 0.72f, 0.22f, visibility));

		// Frame rectangles are from the Sonic 1 RSDKv4 Title/Logo script.
		drawer.drawRect(Recti(120, 3, 160, 46), mRSDKv4TitleTexture, Recti(255, 90, 256, 74), Color(1.0f, 1.0f, 1.0f, visibility));
		drawer.drawRect(Recti(120, 49, 160, 46), mRSDKv4TitleTexture, Recti(255, 167, 256, 74), Color(1.0f, 1.0f, 1.0f, visibility));
		drawer.drawRect(Recti(182, 85, 36, 9), mRSDKv4TitleTexture, Recti(182, 210, 71, 17), Color(0.95f, 0.95f, 0.95f, 0.9f * visibility));

		const int rowTop = 101;
		const int rowStep = 13;
		for (size_t line = 0; line < mMenuEntries.size(); ++line)
		{
			const auto& entry = mMenuEntries[line];
			const std::string& entryText = entry.mOptions.empty() ? entry.mText : entry.mOptions[entry.mSelectedIndex].mText;
			const bool isSelected = ((int)line == mMenuEntries.mSelectedEntryIndex);
			const bool isSelectable = entry.isFullyInteractable();
			const int py = rowTop + (int)line * rowStep;
			if (isSelected)
			{
				drawer.drawRect(Recti(70, py - 1, 256, 12), Color(0.88f, 0.65f, 0.08f, (0.18f + pulse * 0.12f) * visibility));
			}
			const Color color = !isSelectable ? Color(0.48f, 0.55f, 0.62f, 0.45f * visibility) :
				(isSelected ? Color(1.0f, 0.96f, 0.60f, visibility) : Color(0.94f, 0.97f, 1.0f, 0.92f * visibility));
			drawer.printText(global::mOxyfontSmallNoOutline, Recti(82, py, 236, 11), entryText, 4, color);
		}

		// RSDKv4 Start prompt cadence: visible for 30 frames, hidden for 30 frames.
		if ((((int)(mMenuAnimationTime * 2.0f)) & 1) == 0)
		{
			drawer.printText(global::mOxyfontSmallNoOutline, Recti(0, 211, 400, 10), "PRESS START / A", 4,
				Color(1.0f, 0.91f, 0.52f, (0.72f + pulse * 0.28f) * visibility));
		}
	}
	else
#endif
	{
	// A compact 16-bit-inspired front end.  The original RSDKv4 data pack is
	// intentionally kept external; this renderer uses S3AIR's existing fonts
	// and menu actions instead of copying proprietary source artwork into the repo.
	drawer.drawRect(Recti(0, 0, 400, 224), Color(0.02f, 0.05f, 0.16f, 0.18f * visibility));

	// Framed menu panel with a restrained blue / gold palette.
	drawer.drawRect(Recti(58, 63, 284, 132), Color(0.0f, 0.0f, 0.0f, 0.42f * visibility));
	drawer.drawRect(Recti(55, 60, 284, 132), Color(0.02f, 0.12f, 0.30f, 0.84f * visibility));
	drawer.drawRect(Recti(55, 60, 284, 2), Color(0.35f, 0.75f, 1.0f, visibility));
	drawer.drawRect(Recti(55, 190, 284, 2), Color(0.35f, 0.75f, 1.0f, visibility));
	drawer.drawRect(Recti(55, 60, 2, 132), Color(0.35f, 0.75f, 1.0f, visibility));
	drawer.drawRect(Recti(337, 60, 2, 132), Color(0.35f, 0.75f, 1.0f, visibility));

	// Keep S3AIR branding, but present it in a classic title-menu hierarchy.
	drawer.printText(global::mSonicFontC, Recti(0, 22, 400, 24), "SONIC 3 A.I.R.", 4, Color(1.0f, 1.0f, 1.0f, visibility));
	drawer.printText(global::mOxyfontSmallNoOutline, Recti(0, 46, 400, 10), "CLASSIC MENU", 4, Color(0.55f, 0.82f, 1.0f, visibility));

	const int rowTop = (mMenuEntries.size() > 6) ? 68 : 72;
	const int rowStep = (mMenuEntries.size() > 6) ? 17 : 18;
	for (size_t line = 0; line < mMenuEntries.size(); ++line)
	{
		const auto& entry = mMenuEntries[line];
		const std::string& entryText = entry.mOptions.empty() ? entry.mText : entry.mOptions[entry.mSelectedIndex].mText;
		const bool isSelected = ((int)line == mMenuEntries.mSelectedEntryIndex);
		const bool isSelectable = entry.isFullyInteractable();
		const int py = rowTop + (int)line * rowStep;
		const float selectedAlpha = isSelected ? (0.14f + pulse * 0.12f) : 0.0f;

		if (isSelected)
		{
			drawer.drawRect(Recti(70, py - 1, 256, 16), Color(0.92f, 0.67f, 0.08f, selectedAlpha * visibility));
			drawer.drawRect(Recti(70, py - 1, 3, 16), Color(1.0f, 0.88f, 0.24f, visibility));
			drawer.drawRect(Recti(323, py - 1, 3, 16), Color(1.0f, 0.88f, 0.24f, visibility));
		}

		const Color color = !isSelectable ? Color(0.48f, 0.55f, 0.62f, 0.45f * visibility) :
			(isSelected ? Color(1.0f, 0.96f, 0.60f, visibility) : Color(0.94f, 0.97f, 1.0f, 0.92f * visibility));
		const int horizontalNudge = isSelected ? 2 : 0;
		drawer.printText(global::mSonicFontC, Recti(78 + horizontalNudge, py, 240, 14), entryText, 4, color);
		if (line + 1 < mMenuEntries.size())
			drawer.drawRect(Recti(88, py + rowStep - 2, 220, 1), Color(0.45f, 0.68f, 0.86f, 0.24f * visibility));
	}

	}

	const char* footerText = "UP / DOWN   SELECT   BACK";
#if defined(PLATFORM_ANDROID)
	if (!mRSDKImportMessage.empty())
		footerText = mRSDKImportMessage.c_str();
#endif
	drawer.printText(global::mOxyfontSmallNoOutline, Recti(0, 199, 400, 10), footerText, 4, Color(0.78f, 0.88f, 0.98f, 0.72f * visibility));

	// Version and developer-state indicators remain available in the same place.
	{
		int px = (int)(mRect.width - ((Configuration::instance().mPerformanceDisplay != 0) ? 32 : 2) + (1.0f - mVisibility) * 100.0f);
		std::wstring text = L"\x02c5" BUILD_STRING L" " BUILD_VARIANT;
		drawer.printText(global::mSmallfont, Vec2i(px, 1), text, 3, Color(0.2f, 0.2f, 0.2f, mVisibility * 0.3f));
		px -= 6 + global::mSmallfont.getWidth(text);
		if (EngineMain::getDelegate().useDeveloperFeatures())
		{
			drawer.printText(global::mSmallfont, Vec2i(px, 1), "DEV MODE", 3, Color(0.6f, 0.2f, 0.2f, mVisibility * 0.3f));
		}
		else
		{
			const uint32 value = ConfigurationImpl::instance().mActiveGameSettings->getValue((uint32)SharedDatabase::Setting::SETTING_FIX_GLITCHES);
			if (value < 2)
			{
				const char* txt = (value == 0) ? "NO GLITCH FIXES" : "ONLY BASIC FIXES";
				drawer.printText(global::mSmallfont, Vec2i(px, 1), txt, 3, Color(0.6f, 0.2f, 0.2f, mVisibility * 0.3f));
			}
		}
	}

	drawer.performRendering();
}

void MainMenu::triggerStartNormalGame()
{
	playMenuSound(0x63);
	mState = State::FADE_TO_DATASELECT;
	GameApp::instance().getGameView().startFadingOut();
}

void MainMenu::triggerStartActSelect()
{
	playMenuSound(0x63);
	mState = State::FADE_TO_ACTSELECT;
	GameApp::instance().getGameView().startFadingOut();
}

void MainMenu::startNormalGame()
{
	// Init simulation
	Game::instance().startIntoDataSelect();
	GameApp::instance().onStartGame();
	mMenuBackground->setGameStartedMenu();
}

void MainMenu::openActSelectMenu()
{
	// Init simulation
	Game::instance().startIntoActSelect();
	GameApp::instance().onStartGame();
	mMenuBackground->setGameStartedMenu();
}

void MainMenu::openTimeAttack()
{
	playMenuSound(0x63);
	mMenuBackground->openTimeAttackMenu();
	mState = State::FADE_TO_SUBMENU;
}

void MainMenu::openOptions()
{
	playMenuSound(0x63);
	mMenuBackground->openOptions();
	mState = State::FADE_TO_SUBMENU;
}

void MainMenu::openExtras()
{
	playMenuSound(0x63);
	mMenuBackground->openExtras();
	mState = State::FADE_TO_SUBMENU;
}

void MainMenu::openMods()
{
	playMenuSound(0x63);
	mMenuBackground->openMods();
	mState = State::FADE_TO_SUBMENU;
}

#if defined(PLATFORM_ANDROID)
void MainMenu::importRSDKDataPack()
{
	mRSDKImportMessage = "SELECT DATA.RSDK";
	AndroidJavaInterface::instance().openFileSelectionDialog();
}

void MainMenu::updateRSDKDataImport()
{
	AndroidJavaInterface& android = AndroidJavaInterface::instance();
	AndroidJavaInterface::FileSelection& selection = android.getFileSelection();
	if (selection.mDialogResult == AndroidJavaInterface::BinaryDialogResult::SUCCESS)
	{
		RSDKv4DataPackReader reader;
		std::string error;
		if (reader.open(selection.mFileContent, error))
		{
			if (android.saveRSDKDataPack(selection.mFileContent))
			{
				if (mountRSDKv4DataPack(std::move(selection.mFileContent), error))
				{
					// A newly imported pack must invalidate the previous title-sheet cache.
					mRSDKv4TitleTextureAttempted = false;
					mRSDKv4TitleTextureLoaded = false;
					std::vector<uint8> smokeTest;
					const bool assetReadOK = FTX::FileSystem->readFile(L"RSDKv4/Data/Game/StringList.txt", smokeTest) && !smokeTest.empty();
					mRSDKImportMessage = assetReadOK ? "RSDKv4 ASSET READ OK" : "RSDKv4 INDEX MOUNTED";
				}
				else
				{
					mRSDKImportMessage = "RSDKv4 MOUNT FAILED";
				}
			}
			else
			{
				mRSDKImportMessage = "RSDKv4 SAVE FAILED";
			}
		}
		else
		{
			mRSDKImportMessage = "INVALID RSDKv4 DATA";
		}
		android.resetFileSelection();
	}
	else if (selection.mDialogResult == AndroidJavaInterface::BinaryDialogResult::FAILED)
	{
		mRSDKImportMessage = "IMPORT CANCELLED";
		android.resetFileSelection();
	}
}
#endif

void MainMenu::exitGame()
{
	AudioOut::instance().fadeOutChannel(0, 0.25f);
	GameApp::instance().getGameView().startFadingOut(0.25f);
	mMenuBackground->startTransition(MenuBackground::Target::TITLE);
	mState = State::FADE_TO_EXIT;
}
