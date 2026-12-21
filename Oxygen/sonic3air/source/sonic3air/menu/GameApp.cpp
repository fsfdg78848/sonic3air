/*
*	Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
*	Copyright (C) 2017-2026 by Eukaryot
*
*	Published under the GNU GPLv3 open source software license, see license.txt
*	or https://www.gnu.org/licenses/gpl-3.0.en.html
*/

#include "sonic3air/pch.h"
#include "sonic3air/menu/GameApp.h"
#include "sonic3air/menu/GameMenuManager.h"
#include "sonic3air/menu/MenuBackground.h"
#include "sonic3air/menu/PauseMenu.h"
#include "sonic3air/menu/SharedResources.h"
#include "sonic3air/menu/TimeAttackResultsMenu.h"
#include "sonic3air/menu/context/ApplicationContextMenu.h"
#include "sonic3air/menu/overlays/SecretUnlockedWindow.h"
#include "sonic3air/menu/overlays/SkippableCutsceneWindow.h"
#include "sonic3air/audio/AudioOut.h"
#include "sonic3air/data/SharedDatabase.h"
#include "sonic3air/Game.h"

#include "oxygen/application/Application.h"
#include "oxygen/application/Configuration.h"
#include "oxygen/application/gameview/GameView.h"
#include "oxygen/application/input/ControlsIn.h"
#include "oxygen/application/input/InputManager.h"
#include "oxygen/application/video/VideoOut.h"
#include "oxygen/engine/EngineMain.h"
#include "oxygen/file/RSDKv4DataPack.h"
#include <utility>
#include <algorithm>
#include <array>
#include <cmath>

#if defined(PLATFORM_ANDROID)
namespace
{
	bool decodeBase64Image(const std::vector<uint8>& encoded, std::vector<uint8>& decoded)
	{
		decoded.clear();
		uint32 accumulator = 0;
		int bitCount = -8;
		for (uint8 character : encoded)
		{
			if (character == ' ' || character == '\t' || character == '\r' || character == '\n')
				continue;
			if (character == '=')
				break;
			int value = -1;
			if (character >= 'A' && character <= 'Z') value = character - 'A';
			else if (character >= 'a' && character <= 'z') value = character - 'a' + 26;
			else if (character >= '0' && character <= '9') value = character - '0' + 52;
			else if (character == '+') value = 62;
			else if (character == '/') value = 63;
			if (value < 0)
				return false;
			accumulator = (accumulator << 6) | (uint32)value;
			bitCount += 6;
			if (bitCount >= 0)
			{
				decoded.push_back((uint8)((accumulator >> bitCount) & 0xff));
				bitCount -= 8;
			}
		}
		return !decoded.empty();
	}

	bool loadRSDKv4IntroTexture(DrawerTexture& texture, const wchar_t* filename, const char* format)
	{
		std::vector<uint8> encoded;
		if (!FTX::FileSystem->readFile(filename, encoded))
			return false;
		std::vector<uint8> pngData;
		if (!decodeBase64Image(encoded, pngData))
			return false;
		MemInputStream stream(pngData.data(), pngData.size());
		Bitmap bitmap;
		Bitmap::LoadResult result;
		if (!bitmap.decode(stream, result, format))
			return false;
		texture.accessBitmap().swap(bitmap);
		texture.bitmapUpdated();
		return true;
	}

	struct IntroPoint3D
	{
		float x;
		float y;
		float z;
	};

	Vec2f projectIntroPoint(const IntroPoint3D& point, float yaw, float cameraDistance, float focalLength, int screenWidth, int screenHeight)
	{
		const float cosine = std::cos(yaw);
		const float sine = std::sin(yaw);
		const float cameraX = point.x * cosine + point.z * sine;
		const float cameraZ = -point.x * sine + point.z * cosine;
		const float perspective = focalLength / std::max(cameraDistance - cameraZ, 24.0f);
		return Vec2f(screenWidth * 0.5f + cameraX * perspective, screenHeight * 0.48f + point.y * perspective);
	}

	void drawIntroSolidQuad(Drawer& drawer, const Vec2f points[4], const Color& color)
	{
		const int indices[6] = { 0, 1, 2, 2, 1, 3 };
		std::vector<DrawerMeshVertex_P2_C4> triangles(6);
		for (int i = 0; i < 6; ++i)
		{
			triangles[i].mPosition = points[indices[i]];
			triangles[i].mColor = color;
		}
		drawer.drawMesh(triangles);
	}

	void drawIntroTexturedQuad(Drawer& drawer, DrawerTexture& texture, const Vec2f points[4])
	{
		DrawerMeshVertex quad[4];
		for (int i = 0; i < 4; ++i)
			quad[i].mPosition = points[i];
		quad[0].mTexcoords.set(0.0f, 0.0f);
		quad[1].mTexcoords.set(1.0f, 0.0f);
		quad[2].mTexcoords.set(0.0f, 1.0f);
		quad[3].mTexcoords.set(1.0f, 1.0f);
		drawer.drawQuad(quad, texture);
	}

	void drawRSDKv4BoxIntro(Drawer& drawer, DrawerTexture& titleSceneTexture, DrawerTexture& boxTexture, DrawerTexture& logoTexture, std::array<DrawerTexture, 6>& orbitTextures, float time, int screenWidth, int screenHeight)
	{
		// First stage is the white carousel scene; it transitions to the blue box-art stage.
		const float stageBlend = std::min(std::max((time - 5.9f) / 0.8f, 0.0f), 1.0f);
		const int horizonY = screenHeight * 68 / 100;
		const int horizonHeight = std::max(5, screenHeight * 6 / 100);
		const float skyTone = 1.0f - 0.36f * stageBlend;
		drawer.drawRect(Recti(0, 0, screenWidth, screenHeight), Color(1.0f, 1.0f, 1.0f));
		drawer.drawRect(Recti(0, 0, screenWidth, horizonY), Color(skyTone, skyTone + 0.05f * stageBlend, 1.0f));
		drawer.drawRect(Recti(0, horizonY, screenWidth, horizonHeight), Color(1.0f - stageBlend, 1.0f - stageBlend, 1.0f - stageBlend));
		drawer.drawRect(Recti(0, horizonY + horizonHeight, screenWidth, screenHeight - horizonY - horizonHeight), Color(1.0f, 1.0f, 1.0f));

		if (time < 6.3f && titleSceneTexture.isValid())
		{
			const Rectf titleRect(screenWidth * 0.045f, 0.0f, screenWidth * 0.38f, screenHeight * 0.52f);
			drawer.drawRect(titleRect, titleSceneTexture);
		}

		const float firstTurn = std::min(std::max(time / 6.2f, 0.0f), 1.0f);
		const float finalTurn = std::min(std::max((time - 6.2f) / 2.5f, 0.0f), 1.0f);
		const float finalEase = finalTurn * finalTurn * (3.0f - 2.0f * finalTurn);
		const float yaw = time < 6.2f ? (1.18f - 0.72f * firstTurn) : (0.46f * (1.0f - finalEase));
		const float cameraDistance = time < 6.2f ? 204.0f : (204.0f - 41.0f * finalEase);
		const float focalLength = 246.0f;

		if (time < 6.25f)
		{
			struct OrbitCard { int index; float x; float y; float z; float cameraZ; };
			std::array<OrbitCard, 6> cards;
			for (int i = 0; i < 6; ++i)
			{
				const float angle = time * 0.88f + (float)i * (2.0f * PI_FLOAT / 6.0f);
				const float x = std::cos(angle) * 83.0f;
				const float z = std::sin(angle) * 38.0f;
				const float cameraZ = -x * std::sin(yaw) + z * std::cos(yaw);
				cards[i] = { i, x, std::sin(angle * 1.7f + time) * 4.0f, z, cameraZ };
			}
			std::sort(cards.begin(), cards.end(), [](const OrbitCard& a, const OrbitCard& b) { return a.cameraZ < b.cameraZ; });
			for (const OrbitCard& card : cards)
			{
				DrawerTexture& texture = orbitTextures[(size_t)card.index];
				if (!texture.isValid())
					continue;
				const float halfWidth = 13.0f;
				const float halfHeight = 19.0f;
				const IntroPoint3D corners3D[4] =
				{
					{ card.x - halfWidth, card.y - halfHeight, card.z },
					{ card.x + halfWidth, card.y - halfHeight, card.z },
					{ card.x - halfWidth, card.y + halfHeight, card.z },
					{ card.x + halfWidth, card.y + halfHeight, card.z }
				};
				Vec2f corners[4];
				for (int k = 0; k < 4; ++k)
					corners[k] = projectIntroPoint(corners3D[k], yaw, cameraDistance, focalLength, screenWidth, screenHeight);
				Vec2f border[4];
				const float borderSize = 2.0f;
				border[0].set(corners[0].x - borderSize, corners[0].y - borderSize);
				border[1].set(corners[1].x + borderSize, corners[1].y - borderSize);
				border[2].set(corners[2].x - borderSize, corners[2].y + borderSize);
				border[3].set(corners[3].x + borderSize, corners[3].y + borderSize);
				drawIntroSolidQuad(drawer, border, Color(0.025f, 0.035f, 0.065f, 0.96f));
				drawIntroTexturedQuad(drawer, texture, corners);
			}
		}

		for (int i = 0; i < 24; ++i)
		{
			const float angle = (float)i * (2.0f * PI_FLOAT / 24.0f);
			const IntroPoint3D point = { std::cos(angle) * 88.0f, 38.0f, std::sin(angle) * 39.0f };
			const Vec2f p = projectIntroPoint(point, yaw, cameraDistance, focalLength, screenWidth, screenHeight);
			drawer.drawRect(Recti(roundToInt(p.x) - 3, roundToInt(p.y) - 1, 7, 3), Color(0.88f, 0.035f, 0.055f));
		}

		if (time >= 6.15f)
		{
		drawer.drawRect(Recti(screenWidth / 2 - 72, screenHeight * 4 / 5, 144, 7), Color(0.0f, 0.0f, 0.0f, 0.38f));
		const float halfWidth = 36.0f;
		const float halfHeight = 50.0f;
		const float halfDepth = 5.5f;
		const float centerY = -3.0f;
		float boxOffsetX = 0.0f;
		float boxOffsetY = 0.0f;
		if (time > 6.6f && time < 8.4f)
		{
			const float logoPhase = (time - 6.6f) / 1.8f;
			const float shift = std::sin(logoPhase * PI_FLOAT);
			boxOffsetX = -screenWidth * 0.15f * shift;
			boxOffsetY = -screenHeight * 0.025f * shift;
		}

		const IntroPoint3D top3D[4] =
		{
			{ -halfWidth, centerY - halfHeight, -halfDepth },
			{  halfWidth, centerY - halfHeight, -halfDepth },
			{ -halfWidth, centerY - halfHeight,  halfDepth },
			{  halfWidth, centerY - halfHeight,  halfDepth }
		};
		Vec2f top[4];
		for (int i = 0; i < 4; ++i)
			top[i] = projectIntroPoint(top3D[i], yaw, cameraDistance, focalLength, screenWidth, screenHeight);
		for (int i = 0; i < 4; ++i)
		{
			top[i].x += boxOffsetX;
			top[i].y += boxOffsetY;
		}
		drawIntroSolidQuad(drawer, top, Color(0.72f, 0.66f, 0.48f));

		const IntroPoint3D side3D[4] =
		{
			{ halfWidth, centerY - halfHeight, -halfDepth },
			{ halfWidth, centerY + halfHeight, -halfDepth },
			{ halfWidth, centerY - halfHeight,  halfDepth },
			{ halfWidth, centerY + halfHeight,  halfDepth }
		};
		Vec2f side[4];
		for (int i = 0; i < 4; ++i)
			side[i] = projectIntroPoint(side3D[i], yaw, cameraDistance, focalLength, screenWidth, screenHeight);
		for (int i = 0; i < 4; ++i)
		{
			side[i].x += boxOffsetX;
			side[i].y += boxOffsetY;
		}
		drawIntroSolidQuad(drawer, side, Color(0.30f, 0.035f, 0.045f));

		const IntroPoint3D frontBorder3D[4] =
		{
			{ -halfWidth, centerY - halfHeight, halfDepth + 0.2f },
			{  halfWidth, centerY - halfHeight, halfDepth + 0.2f },
			{ -halfWidth, centerY + halfHeight, halfDepth + 0.2f },
			{  halfWidth, centerY + halfHeight, halfDepth + 0.2f }
		};
		Vec2f frontBorder[4];
		for (int i = 0; i < 4; ++i)
			frontBorder[i] = projectIntroPoint(frontBorder3D[i], yaw, cameraDistance, focalLength, screenWidth, screenHeight);
		for (int i = 0; i < 4; ++i)
		{
			frontBorder[i].x += boxOffsetX;
			frontBorder[i].y += boxOffsetY;
		}
		drawIntroSolidQuad(drawer, frontBorder, Color(0.035f, 0.018f, 0.028f));

		if (boxTexture.isValid())
		{
			const float coverWidth = 34.0f;
			const float coverHeight = 47.0f;
			const IntroPoint3D cover3D[4] =
			{
				{ -coverWidth, centerY - coverHeight, halfDepth + 0.5f },
				{  coverWidth, centerY - coverHeight, halfDepth + 0.5f },
				{ -coverWidth, centerY + coverHeight, halfDepth + 0.5f },
				{  coverWidth, centerY + coverHeight, halfDepth + 0.5f }
			};
			Vec2f cover[4];
			for (int i = 0; i < 4; ++i)
				cover[i] = projectIntroPoint(cover3D[i], yaw, cameraDistance, focalLength, screenWidth, screenHeight);
			for (int i = 0; i < 4; ++i)
			{
				cover[i].x += boxOffsetX;
				cover[i].y += boxOffsetY;
			}
			drawIntroTexturedQuad(drawer, boxTexture, cover);
		}
		}

		if (logoTexture.isValid() && time >= 6.65f && time <= 8.45f)
		{
			const float fadeIn = std::min((time - 6.65f) / 0.35f, 1.0f);
			const float fadeOut = std::min((8.45f - time) / 0.35f, 1.0f);
			const float alpha = std::max(0.0f, std::min(fadeIn, fadeOut));
			const Rectf logoRect(screenWidth * 0.53f, screenHeight * 0.30f, screenWidth * 0.34f, screenHeight * 0.29f);
			drawer.drawRect(logoRect, logoTexture, Color(1.0f, 1.0f, 1.0f, alpha));
		}

		if (time >= 6.65f && (((int)((time - 6.65f) * 2.0f) & 1) == 0))
		{
			drawer.printText(global::mOxyfontSmallNoOutline, Recti(roundToInt(screenWidth * 0.43f), screenHeight - 27, roundToInt(screenWidth * 0.40f), 15), "TOUCH TO START", 4,
				Color(0.015f, 0.025f, 0.08f, 0.98f));
		}
	}
}
#endif

#if defined(PLATFORM_ANDROID)
	#include "oxygen/platform/android/AndroidJavaInterface.h"
#endif
#include "oxygen/helper/FileHelper.h"
#include "oxygen/menu/imgui/ImGuiManager.h"
#include "oxygen/menu/imgui/implementations/ImGuiFileBrowser.h"
#include "oxygen/platform/PlatformFunctions.h"
#include "oxygen/rendering/utils/RenderUtils.h"
#include "oxygen/simulation/EmulatorInterface.h"
#include "oxygen/simulation/Simulation.h"


namespace
{
	static const constexpr float DISCLAIMER_FADE_IN_TIME  = 0.8f;
	static const constexpr float DISCLAIMER_FADE_OUT_TIME = 0.2f;
}


GameApp::GameApp() :
	mGameMenuManager(new GameMenuManager()),
	mMenuBackground(new MenuBackground()),
	mPauseMenu(new PauseMenu()),
	mTimeAttackResultsMenu(new TimeAttackResultsMenu())
{
	mGameMenuManager->initWithRoot(*mMenuBackground);
}

GameApp::~GameApp()
{
	delete mGameMenuManager;
	delete mMenuBackground;
	delete mPauseMenu;
	delete mTimeAttackResultsMenu;
	delete mSecretUnlockedWindow;
	delete mSkippableCutsceneWindow;
}

void GameApp::initialize()
{
	// Init shared resources
	global::loadSharedResources();

#if defined(PLATFORM_ANDROID)
	// Restore the external RSDKv4 data pack, if the user imported one earlier.
	std::vector<uint8> rsdkDataPack;
	if (AndroidJavaInterface::instance().loadRSDKDataPack(rsdkDataPack))
	{
		std::string error;
		mountRSDKv4DataPack(std::move(rsdkDataPack), error);
	}
#endif

	mGameView = &Application::instance().getGameView();
	Simulation& simulation = Application::instance().getSimulation();
	simulation.setRunning(false);

	gotoPhase(Configuration::instance().mStartPhase);
	if (Configuration::instance().mLoadLevel >= 0 && Configuration::instance().mLoadLevel <= 0xffff)
	{
		Game::instance().startIntoLevel(Game::Mode::UNDEFINED, 0, Configuration::instance().mLoadLevel, Configuration::instance().mUseCharacters);
	}

	if (nullptr == mApplicationContextMenu)
	{
		mApplicationContextMenu = &createChild<ApplicationContextMenu>();
	}
}

void GameApp::deinitialize()
{
#if defined(PLATFORM_ANDROID)
	unmountRSDKv4DataPack();
#endif
	// Remove children that get explicitly deleted
	if (nullptr != mMenuBackground)
		mGameView->removeChild(*mMenuBackground);
	if (nullptr != mPauseMenu)
		mGameView->removeChild(*mPauseMenu);
	if (nullptr != mTimeAttackResultsMenu)
		mGameView->removeChild(*mTimeAttackResultsMenu);
	if (nullptr != mSecretUnlockedWindow)
		mGameView->removeChild(*mSecretUnlockedWindow);
	if (nullptr != mSkippableCutsceneWindow)
		mGameView->removeChild(*mSkippableCutsceneWindow);
}

void GameApp::mouse(const rmx::MouseEvent& ev)
{
	GuiBase::mouse(ev);
}

void GameApp::keyboard(const rmx::KeyboardEvent& ev)
{
	GuiBase::keyboard(ev);
}

void GameApp::update(float timeElapsed)
{
	GuiBase::update(timeElapsed);

	// Update disclaimer fade-in / fade-out
	{
		const float dt = std::min(timeElapsed, 0.05f);
		if (mCurrentState == State::DISCLAIMER)
		{
			mDisclaimerVisibility = std::min(mDisclaimerVisibility + dt / DISCLAIMER_FADE_IN_TIME, 1.0f);

			mStateTimeout -= dt;
			if (mStateTimeout <= 0.0f || InputManager::instance().anythingPressed())
			{
				gotoPhase(1);
			}
		}
		else
		{
			if (mDisclaimerVisibility > 0.0f)
			{
				mDisclaimerVisibility -= dt / DISCLAIMER_FADE_OUT_TIME;
				if (mDisclaimerVisibility <= 0.0f)
				{
					mDisclaimerVisibility = 0.0f;
					mDisclaimerTexture.clearBitmap();	// Unload to save on RAM
				}
			}
		}
	}

#if defined(PLATFORM_ANDROID)
	if (mCurrentState == State::RSDKV4_BOX_INTRO)
	{
		mRSDKv4IntroTime += std::max(timeElapsed, 0.0f);
		if (mRSDKv4IntroTime >= 6.65f && InputManager::instance().anythingPressed())
		{
			gotoPhase(2);
		}
		return;
	}
#endif

	if (mCurrentState == State::INGAME)
	{
		// Input
		Game::instance().updateSpecialInput(timeElapsed);
	}

	// GUI
	mGameMenuManager->updateMenus();

	if (nullptr != mPauseMenu->getParent() && mPauseMenu->canBeRemoved())
	{
		mGameView->removeChild(*mPauseMenu);
	}

	if (nullptr != mRemoveChild && mRemoveChild->getParent() == mGameView)
	{
		mGameView->removeChild(*mRemoveChild);
		mRemoveChild = nullptr;
	}

	// Make sure the overlay windows are always on top
	if (nullptr != mSecretUnlockedWindow && nullptr != mSecretUnlockedWindow->getParent())
	{
		mSecretUnlockedWindow->getParent()->moveToFront(*mSecretUnlockedWindow);
	}
	if (nullptr != mSkippableCutsceneWindow && nullptr != mSkippableCutsceneWindow->getParent())
	{
		if (mSkippableCutsceneWindow->canBeRemoved())
		{
			mGameView->removeChild(*mSkippableCutsceneWindow);
		}
		else
		{
			mSkippableCutsceneWindow->getParent()->moveToFront(*mSkippableCutsceneWindow);
		}
	}
}

void GameApp::render()
{
	Drawer& drawer = EngineMain::instance().getDrawer();

	if (mDisclaimerVisibility > 0.0f)
	{
		const Rectf rect = RenderUtils::getLetterBoxRect(FTX::screenRect(), (float)mDisclaimerTexture.getWidth() / (float)mDisclaimerTexture.getHeight());
		drawer.setBlendMode(BlendMode::OPAQUE);
		drawer.setSamplingMode(SamplingMode::BILINEAR);
		drawer.drawRect(rect, mDisclaimerTexture, Color(mDisclaimerVisibility, mDisclaimerVisibility, mDisclaimerVisibility));
		drawer.setSamplingMode(SamplingMode::POINT);
		drawer.performRendering();
	}

	GuiBase::render();

#if defined(PLATFORM_ANDROID)
	if (mCurrentState == State::RSDKV4_BOX_INTRO)
	{
		const Recti screenRect = VideoOut::instance().getScreenRect();
		drawer.setSamplingMode(SamplingMode::BILINEAR);
		drawRSDKv4BoxIntro(drawer, mRSDKv4IntroTitleTexture, mRSDKv4IntroBoxTexture, mRSDKv4IntroLogoTexture, mRSDKv4OrbitTextures, mRSDKv4IntroTime, screenRect.width, screenRect.height);
		drawer.performRendering();
		drawer.setSamplingMode(SamplingMode::POINT);
	}
#endif
}

void GameApp::onStartGame()
{
	mCurrentState = State::INGAME;
	mRemoveChild = mMenuBackground;
	mGameView->setFadedIn();
}

void GameApp::openTitleScreen()
{
	mRemoveChild = mMenuBackground;
	mGameView->setFadedIn();
	gotoPhase(1);
}

void GameApp::openMainMenu()
{
	Application::instance().getSimulation().setRunning(false);
	AudioOut::instance().stopSoundContext(AudioOut::CONTEXT_INGAME + AudioOut::CONTEXT_MUSIC);
	AudioOut::instance().stopSoundContext(AudioOut::CONTEXT_INGAME + AudioOut::CONTEXT_SOUND);

	if (mPauseMenu->getParent() == mGameView)
		mGameView->removeChild(*mPauseMenu);
	if (mTimeAttackResultsMenu->getParent() == mGameView)
		mGameView->removeChild(*mTimeAttackResultsMenu);

	mCurrentState = State::MAIN_MENU;
	mGameView->addChild(*mMenuBackground);
	mGameView->startFadingIn();

	mGameMenuManager->forceRemoveAll();
	mMenuBackground->openGameStartedMenu();

	Game::instance().resetCurrentMode();
}

void GameApp::openOptionsMenuInGame()
{
	mRestoreGameResolution = VideoOut::instance().getScreenRect().getSize();
	Application::instance().getSimulation().setSpeed(0.0f);

	mCurrentState = State::INGAME_OPTIONS;

	mPauseMenu->setEnabled(false);
	mGameView->addChild(*mMenuBackground);
	mGameView->startFadingIn();
	mMenuBackground->openOptions(true);
}

void GameApp::onFadedOutOptions()
{
	if (mCurrentState == State::INGAME_OPTIONS)
	{
		// Coming from in-game options, then go back into the game
		if (mMenuBackground->getParent() == mGameView)
			mGameView->removeChild(*mMenuBackground);

		mPauseMenu->setEnabled(true);
		mPauseMenu->onReturnFromOptions();

		ControlsIn::instance().setAllIgnores();

		VideoOut::instance().setScreenSize(mRestoreGameResolution);

		GameApp::instance().getGameView().startFadingIn(0.1f);

		// TODO: Fade out the context instead
		AudioOut::instance().stopSoundContext(AudioOut::CONTEXT_MENU + AudioOut::CONTEXT_MUSIC);

		Application::instance().getSimulation().setSpeed(1.0f);

		mCurrentState = State::INGAME;
	}
}

void GameApp::onGamePaused(bool canRestart)
{
	showSkippableCutsceneWindow(false);

	Application::instance().getSimulation().setSpeed(0.0f);
	AudioOut::instance().pauseSoundContext(AudioOut::CONTEXT_INGAME + AudioOut::CONTEXT_MUSIC);
	AudioOut::instance().pauseSoundContext(AudioOut::CONTEXT_INGAME + AudioOut::CONTEXT_SOUND);

	mPauseMenu->enableRestart(canRestart);
	mPauseMenu->onFadeIn();
	if (nullptr == mPauseMenu->getParent())
	{
		mGameView->addChild(*mPauseMenu);
	}
}

void GameApp::restartTimeAttack()
{
	mCurrentState = State::INGAME;
	Game::instance().restartTimeAttack(true);
	mGameView->removeChild(*mTimeAttackResultsMenu);
}

void GameApp::returnToMenu()
{
	openMainMenu();
}

void GameApp::showTimeAttackResults(int hundreds, const std::vector<int>& otherTimes)
{
	mCurrentState = State::TIME_ATTACK_RESULTS;
	if (mTimeAttackResultsMenu->getParent() != mGameView)
	{
		mTimeAttackResultsMenu->setYourTime(hundreds);
		for (int time : otherTimes)
		{
			mTimeAttackResultsMenu->addOtherTime(time);
		}
		mTimeAttackResultsMenu->onFadeIn();

		mGameView->addChild(*mTimeAttackResultsMenu);
	}
}

void GameApp::enableStillImageBlur(bool enable, float timeout)
{
	mGameView->setStillImageMode(enable ? GameView::StillImageMode::BLURRING : GameView::StillImageMode::NONE, timeout);
}

void GameApp::showUnlockedWindow(SecretUnlockedWindow::EntryType entryType, const std::string& title, const std::string& content)
{
	if (nullptr == mSecretUnlockedWindow)
	{
		mSecretUnlockedWindow = new SecretUnlockedWindow();
	}
	mGameView->addChild(*mSecretUnlockedWindow);
	mSecretUnlockedWindow->show(entryType, title, content, (entryType == SecretUnlockedWindow::EntryType::SECRET) ? 0x68 : 0x63);
}

void GameApp::showSkippableCutsceneWindow(bool show)
{
	if (nullptr == mSkippableCutsceneWindow)
	{
		if (!show)
			return;
		mSkippableCutsceneWindow = &mGameView->createChild<SkippableCutsceneWindow>();
	}
	else
	{
		if (nullptr == mSkippableCutsceneWindow->getParent())
			mGameView->addChild(*mSkippableCutsceneWindow);
	}
	mSkippableCutsceneWindow->show(show);
}

bool GameApp::supportsFileBrowser()
{
#if defined(SUPPORT_IMGUI)
	return true;
#else
	return false;
#endif
}

bool GameApp::openFileBrowser()
{
#if defined(SUPPORT_IMGUI)
	ImGuiManager::instance().getOrAddImGuiContentProvider<ImGuiFileBrowser>(100);
	return true;
#else
	return false;
#endif
}

void GameApp::gotoPhase(int phaseNumber)
{
	switch (phaseNumber)
	{
		case 0:
		{
			// Start with the disclaimer
			mCurrentState = State::DISCLAIMER;
			mStateTimeout = 8.0f;
			InputManager::instance().setTouchInputMode(InputManager::TouchInputMode::FULLSCREEN_START);

			// Load disclaimer texture if not done already
			if (!mDisclaimerTexture.isValid())
			{
				FileHelper::loadTexture(mDisclaimerTexture, L"data/images/menu/disclaimer.png");
			}
			break;
		}

		case 1:
		{
			// Show the imported RSDKv4 box-art intro before opening the S3AIR menu.
#if defined(PLATFORM_ANDROID)
			if (isRSDKv4DataPackMounted() && !mRSDKv4IntroShown && loadRSDKv4IntroTexture(mRSDKv4IntroBoxTexture, L"data/images/menu/rsdkv4_box_cover.b64", "png"))
			{
				static const wchar_t* orbitImagePaths[6] =
				{
					L"data/sprites/zone_preview/zone01_act1a.bmp",
					L"data/sprites/zone_preview/zone02_act1a.bmp",
					L"data/sprites/zone_preview/zone03_act1a.bmp",
					L"data/sprites/zone_preview/zone04_act1a.bmp",
					L"data/sprites/zone_preview/zone05_act1a.bmp",
					L"data/sprites/zone_preview/zone06_act1a.bmp"
				};
				for (size_t i = 0; i < mRSDKv4OrbitTextures.size(); ++i)
					FileHelper::loadTexture(mRSDKv4OrbitTextures[i], orbitImagePaths[i], false);
				loadRSDKv4IntroTexture(mRSDKv4IntroLogoTexture, L"data/images/menu/rsdkv4_sonic_logo.b64", "png");
				loadRSDKv4IntroTexture(mRSDKv4IntroTitleTexture, L"data/images/menu/rsdkv4_title_scene.b64", "jpg");
				mRSDKv4IntroShown = true;
				mRSDKv4IntroTime = 0.0f;
				mCurrentState = State::RSDKV4_BOX_INTRO;
				break;
			}
#endif
			// Standard S3AIR intro remains unchanged without an imported RSDKv4 pack.
			mCurrentState = State::TITLE_SCREEN;
			Game::instance().startIntoTitleScreen();
			break;
		}

		case 2:
		{
			// Start with the main menu
			openMainMenu();
			break;
		}

		case 3:
		{
			// Start in-game
			mCurrentState = State::INGAME;
			Game::instance().resetCurrentMode();
			Simulation& simulation = Application::instance().getSimulation();
			simulation.setRunning(true);
			break;
		}
	}
}
