/*
*	Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
*	Copyright (C) 2017-2026 by Eukaryot
*
*	Published under the GNU GPLv3 open source software license, see license.txt
*	or https://www.gnu.org/licenses/gpl-3.0.en.html
*/

#include "sonic3air/pch.h"
#include "sonic3air/Game.h"
#include "sonic3air/ConfigurationImpl.h"
#include "sonic3air/audio/AudioOut.h"
#include "sonic3air/data/SharedDatabase.h"
#include "sonic3air/data/TimeAttackData.h"
#include "sonic3air/helper/GameUtils.h"
#include "sonic3air/helper/DiscordIntegration.h"
#include "sonic3air/menu/GameApp.h"
#include "sonic3air/menu/SharedResources.h"
#include "sonic3air/scriptimpl/ScriptImplementations.h"

#include "oxygen/application/Application.h"
#include "oxygen/application/Configuration.h"
#include "oxygen/application/gameview/GameView.h"
#include "oxygen/application/input/ControlsIn.h"
#include "oxygen/application/input/InputManager.h"
#include "oxygen/application/video/VideoOut.h"
#include "oxygen/drawing/software/Blitter.h"
#include "oxygen/engine/modding/ModManager.h"
#include "oxygen/helper/FileHelper.h"
#include "oxygen/rendering/parts/RenderParts.h"
#include "oxygen/simulation/CodeExec.h"
#include "oxygen/simulation/EmulatorInterface.h"
#include "oxygen/simulation/Simulation.h"

#include <lemon/program/function/FunctionWrapper.h>
#include <lemon/program/Module.h>
#include <lemon/program/ModuleBindingsBuilder.h>


namespace
{
	const constexpr float CUTSCENE_SKIPPING_SPEED = 4.0f;	// Should be more or less "unique", not one of the debug game speeds (3.0f or 5.0f)

	void setDiscordDetails(lemon::StringRef text)
	{
		if (text.isValid())
			DiscordIntegration::setModdedDetails(text.getString());
	}

	void setDiscordState(lemon::StringRef text)
	{
		if (text.isValid())
			DiscordIntegration::setModdedState(text.getString());
	}

	void setDiscordLargeImage(lemon::StringRef imageName)
	{
		if (imageName.isValid())
			DiscordIntegration::setModdedLargeImage(imageName.getString());
	}

	void setDiscordSmallImage(lemon::StringRef imageName)
	{
		if (imageName.isValid())
			DiscordIntegration::setModdedSmallImage(imageName.getString());
	}

	void setUnderwaterAudioEffect(uint8 value)
	{
		AudioOut::instance().enableUnderwaterEffect((float)value / 255.0f);
	}
}


Game::Game()
{
}

void Game::startup(EmulatorInterface& emulatorInterface)
{
	mEmulatorInterface = &emulatorInterface;
	mPlayerRecorder.setEmulatorInterface(emulatorInterface);

	mPlayerProgress.load();
	mBlueSpheresRendering.startup();
	mGameClient.setupClient();
	checkActiveModsUsedFeatures();

	DiscordIntegration::startup();
}

void Game::shutdown()
{
	mPlayerProgress.save();

	DiscordIntegration::shutdown();
}

void Game::update(float timeElapsed)
{
	// Update game client
	mGameClient.updateClient(timeElapsed);

	// Update sprite redirects (like input icons)
	mDynamicSprites.updateSpriteRedirects();

	// Discord rich presence update
	{
		mTimeoutUntilDiscordRefresh -= timeElapsed;
		if (mTimeoutUntilDiscordRefresh <= 0.0f)
		{
			DiscordIntegration::updateInfo(mMode, mSubMode, *mEmulatorInterface);
			mTimeoutUntilDiscordRefresh = 3.0f;
		}
		DiscordIntegration::update();
	}

	if (EngineMain::getDelegate().useDeveloperFeatures() && (FTX::keyState(SDLK_LALT) || FTX::keyState(SDLK_RALT)))
	{
		// Alt + X (and maybe Shift as well) for testing unlock windows
		static bool pressed = false;
		if (FTX::keyState('x') != pressed)
		{
			pressed = !pressed;
			if (pressed)
			{
				if (FTX::keyState(SDLK_LSHIFT))
					GameApp::instance().showUnlockedWindow(SecretUnlockedWindow::EntryType::SECRET, "Secret unlocked!", "Knuckles & Tails character combination can now be selected in Normal Game and Act Select.");
				else
					GameApp::instance().showUnlockedWindow(SecretUnlockedWindow::EntryType::ACHIEVEMENT, "Achievement unlocked!", "Cheated an achievement. Well done!");
			}
		}
	}

	if (mReturnToMenuTriggered)
	{
		Application::instance().getSimulation().setSpeed(0.0f);
		GameApp::instance().returnToMenu();
		mReturnToMenuTriggered = false;
	}
	else if (mRestartTriggered)
	{
		startIntoLevel(mMode, mSubMode, mLastZoneAndAct, mLastCharacters);
		mRestartTriggered = false;
	}
}

void Game::registerScriptBindings(lemon::Module& module)
{
	lemon::ModuleBindingsBuilder builder(module);

	const BitFlagSet<lemon::Function::Flag> defaultFlags(lemon::Function::Flag::ALLOW_INLINE_EXECUTION);
	const BitFlagSet<lemon::Function::Flag> noInlineExecution;

	// Game
	{
		builder.addNativeFunction("Game.getSetting", lemon::wrap(*this, &Game::useSetting), defaultFlags)
			.setParameters("settingId");

		builder.addNativeFunction("Game.setSetting", lemon::wrap(*this, &Game::setSetting), defaultFlags)
			.setParameters("settingId", "value");

		builder.addConstant<uint8>("AI.EASY", 0);
		builder.addConstant<uint8>("AI.STORE", 1);
		builder.addConstant<uint8>("AI.BETTER", 2);

		builder.addNativeFunction("AI.enablePlayer", lemon::wrap(*this, &Game::AI_enablePlayer), defaultFlags)
			.setParameters("playerIndex", "difficulty");

		builder.addNativeFunction("AI.disablePlayer", lemon::wrap(*this, &Game::AI_disablePlayer), defaultFlags)
			.setParameters("playerIndex");

		builder.addNativeFunction("AI.setDifficulty", lemon::wrap(*this, &Game::AI_setDifficulty), defaultFlags)
			.setParameters("playerIndex", "difficulty");

		builder.addNativeFunction("AI.isEnabled", lemon::wrap(*this, &Game::AI_isEnabled), defaultFlags)
			.setParameters("playerIndex");

		builder.addNativeFunction("AI.getDifficulty", lemon::wrap(*this, &Game::AI_getDifficulty), defaultFlags)
			.setParameters("playerIndex");

		builder.addNativeFunction("Game.isSecretUnlocked", lemon::wrap(*this, &Game::isSecretUnlocked), defaultFlags)
			.setParameters("secretId");

		builder.addNativeFunction("Game.setSecretUnlocked", lemon::wrap(*this, &Game::setSecretUnlocked), defaultFlags)
			.setParameters("secretId");

		builder.addNativeFunction("Game.triggerRestart", lemon::wrap(*this, &Game::triggerRestart), defaultFlags);

		builder.addNativeFunction("Game.onGamePause", lemon::wrap(*this, &Game::onGamePause), defaultFlags)
			.setParameters("canRestart");

		builder.addNativeFunction("Game.allowRestartInGamePause", lemon::wrap(*this, &Game::allowRestartInGamePause), defaultFlags)
			.setParameters("canRestart");

		builder.addNativeFunction("Game.onLevelStart", lemon::wrap(*this, &Game::onLevelStart), defaultFlags);

		builder.addNativeFunction("Game.onZoneActCompleted", lemon::wrap(*this, &Game::onZoneActCompleted), defaultFlags)
			.setParameters("zoneAndAct");

		builder.addNativeFunction("Game.onTriggerNextZone", lemon::wrap(*this, &Game::onTriggerNextZone), defaultFlags)
			.setParameters("zoneAndAct");

		builder.addNativeFunction("Game.onFadedOutLoadingZone", lemon::wrap(*this, &Game::onFadedOutLoadingZone), defaultFlags)
			.setParameters("zoneAndAct");

		builder.addNativeFunction("Game.onCharacterDied", lemon::wrap(*this, &Game::onCharacterDied), noInlineExecution)		// No inline execution as this function manipulated the call stack
			.setParameters("playerIndex");

		builder.addNativeFunction("Game.returnToMainMenu", lemon::wrap(*this, &Game::returnToMainMenu), defaultFlags);
		builder.addNativeFunction("Game.openOptionsMenu", lemon::wrap(*this, &Game::openOptionsMenu), defaultFlags);

		builder.addNativeFunction("Game.isNormalGame", lemon::wrap(*this, &Game::isNormalGame), defaultFlags);
		builder.addNativeFunction("Game.isTimeAttack", lemon::wrap(*this, &Game::isTimeAttack), defaultFlags);
		builder.addNativeFunction("Game.onTimeAttackFinish", lemon::wrap(*this, &Game::onTimeAttackFinish), defaultFlags);

		builder.addNativeFunction("Game.changePlanePatternRectAtex", lemon::wrap(*this, &Game::changePlanePatternRectAtex), defaultFlags)
			.setParameters("px", "py", "width", "height", "planeIndex", "atex");

		builder.addNativeFunction("Game.setupBlueSpheresGroundSprites", lemon::wrap(*this, &Game::setupBlueSpheresGroundSprites), defaultFlags);

		builder.addNativeFunction("Game.writeBlueSpheresData", lemon::wrap(*this, &Game::writeBlueSpheresData), defaultFlags)
			.setParameters("targetAddress", "sourceAddress", "px", "py", "rotation");

		builder.addNativeFunction("Game.getAchievementValue", lemon::wrap(*this, &Game::getAchievementValue), defaultFlags)
			.setParameters("achievementId");

		builder.addNativeFunction("Game.setAchievementValue", lemon::wrap(*this, &Game::setAchievementValue), defaultFlags)
			.setParameters("achievementId", "value");

		builder.addNativeFunction("Game.isAchievementComplete", lemon::wrap(*this, &Game::isAchievementComplete), defaultFlags)
			.setParameters("achievementId");

		builder.addNativeFunction("Game.setAchievementComplete", lemon::wrap(*this, &Game::setAchievementComplete), defaultFlags)
			.setParameters("achievementId");

		builder.addNativeFunction("Game.startSkippableCutscene", lemon::wrap(*this, &Game::startSkippableCutscene), defaultFlags);
		builder.addNativeFunction("Game.endSkippableCutscene", lemon::wrap(*this, &Game::endSkippableCutscene), defaultFlags);
		builder.addNativeFunction("Game.isInSkippableCutscene", lemon::wrap(*this, &Game::isInSkippableCutscene), defaultFlags);
	}

	// Discord
	{
		builder.addNativeFunction("Game.setDiscordDetails", lemon::wrap(&setDiscordDetails), defaultFlags)
			.setParameters("text");

		builder.addNativeFunction("Game.setDiscordState", lemon::wrap(&setDiscordState), defaultFlags)
			.setParameters("text");

		builder.addNativeFunction("Game.setDiscordLargeImage", lemon::wrap(&setDiscordLargeImage), defaultFlags)
			.setParameters("imageName");

		builder.addNativeFunction("Game.setDiscordSmallImage", lemon::wrap(&setDiscordSmallImage), defaultFlags)
			.setParameters("imageName");
	}

	// Audio
	{
		builder.addNativeFunction("Game.setUnderwaterAudioEffect", lemon::wrap(&setUnderwaterAudioEffect), defaultFlags)
			.setParameters("value");
	}

	ScriptImplementations::registerScriptBindings(module);
}

uint32 Game::getSetting(uint32 settingId, bool ignoreGameMode) const
{
	const SharedDatabase::Setting* setting = SharedDatabase::getSetting(settingId);

	if (!ignoreGameMode && isInTimeAttackMode())
	{
		// In Time Attack, non-visual settings are always using the default value
		if ((settingId & 0x80000000) == 0)
		{
			const bool explicitlyAllowInTimeAttack = (nullptr != setting && setting->mAllowInTimeAttack);
			if (!explicitlyAllowInTimeAttack)
			{
				// Only exception are the "max control" settings
				if (settingId == SharedDatabase::Setting::SETTING_DROPDASH || settingId == SharedDatabase::Setting::SETTING_SUPER_PEELOUT)
				{
					return (mSubMode == 0x11) ? 1 : 0;
				}
				else
				{
					return (settingId & 0xff);
				}
			}
		}
	}

	if (nullptr != setting)
	{
		const uint32 value = ConfigurationImpl::instance().mActiveGameSettings->getValue(settingId);

		// Special handling for Debug Mode setting in dev mode
		if (settingId == SharedDatabase::Setting::SETTING_DEBUG_MODE)
		{
			if (value == 0)
			{
				if (EngineMain::getDelegate().useDeveloperFeatures() && ConfigurationImpl::instance().mDevModeImpl.mEnforceDebugMode)
					return true;
			}
		}
		return value;
	}
	else
	{
		// Use default value
		return (settingId & 0xff);
	}
}

void Game::setSetting(uint32 settingId, uint32 value)
{
	RMX_CHECK(nullptr != SharedDatabase::getSetting(settingId), "Setting not found", return);
	ConfigurationImpl::instance().mActiveGameSettings->setValue(settingId, value);
}

void Game::checkForUnlockedSecrets(bool saveIfAnyUnlocked)
{
	// Check for unlocked secrets
	uint32 achievementsCompleted = 0;
	for (const SharedDatabase::Achievement& achievement : SharedDatabase::getAchievements())
	{
		if (mPlayerProgress.mAchievements.getAchievementState(achievement.mType) > 0)
		{
			++achievementsCompleted;
		}
	}

	bool anyUnlocked = false;
	for (const SharedDatabase::Secret& secret : SharedDatabase::getSecrets())
	{
		if (secret.mUnlockedByAchievements && !mPlayerProgress.mUnlocks.isSecretUnlocked(secret.mType) && achievementsCompleted >= secret.mRequiredAchievements)
		{
			// Unlock secret now
			mPlayerProgress.mUnlocks.setSecretUnlocked(secret.mType);
			GameApp::instance().showUnlockedWindow(SecretUnlockedWindow::EntryType::SECRET, "Secret unlocked!", secret.mName);
			anyUnlocked = true;
		}
	}

	if (anyUnlocked && saveIfAnyUnlocked)
	{
		mPlayerProgress.save();
	}
}

void Game::unlockSecret(uint32 secretId)
{
	setSecretUnlocked(secretId);
}

void Game::startIntoTitleScreen()
{
	mMode = Mode::TITLE_SCREEN;

	Simulation& simulation = Application::instance().getSimulation();
	simulation.resetState();

	startIntoGameInternal();
}

void Game::startIntoDataSelect()
{
	mMode = Mode::NORMAL_GAME;

	Simulation& simulation = Application::instance().getSimulation();
	simulation.resetIntoGame("EntryFunctions.dataSelect");

	startIntoGameInternal();
}

void Game::startIntoActSelect()
{
	mMode = Mode::ACT_SELECT;

	Simulation& simulation = Application::instance().getSimulation();
	simulation.resetIntoGame("EntryFunctions.actSelectMenu");

	startIntoGameInternal();
}

void Game::startIntoLevel(Mode mode, uint32 submode, uint16 zoneAndAct, uint8 characters)
{
	mMode = mode;
	mSubMode = submode;

	Simulation& simulation = Application::instance().getSimulation();
	simulation.resetIntoGame("EntryFunctions.actSelect");

	startIntoGameInternal();
	mLastZoneAndAct = zoneAndAct;
	mLastCharacters = characters;

	mEmulatorInterface->writeMemory16(0xfffffe10, zoneAndAct);
	mEmulatorInterface->writeMemory16(0xffffff0a, characters);

	if (mMode == Mode::TIME_ATTACK)
	{
		mPlayerRecorder.setMaxGhosts(getSetting(SharedDatabase::Setting::SETTING_TIME_ATTACK_GHOSTS, true));

		const uint8 category = submode;
		std::wstring recBaseFilename;
		const std::wstring recordingsDir = TimeAttackData::getSavePath(zoneAndAct, category, &recBaseFilename);

		if (!recordingsDir.empty())
		{
			mPlayerRecorder.initForDirectory(recordingsDir, recBaseFilename, zoneAndAct, category);
		}
	}

	GameApp::instance().enableStillImageBlur(false);
}

void Game::restartLevel()
{
	Simulation& simulation = Application::instance().getSimulation();
	simulation.getCodeExec().getLemonScriptRuntime().callFunctionByName("restartLevel");
	simulation.setSpeed(simulation.getDefaultSpeed());		// Because it could be paused
}

void Game::restartAtCheckpoint()
{
	Simulation& simulation = Application::instance().getSimulation();
	simulation.getCodeExec().getLemonScriptRuntime().callFunctionByName("restartAtCheckpoint");
	simulation.setSpeed(simulation.getDefaultSpeed());		// Because it could be paused
}

void Game::restartTimeAttack(bool skipFadeout)
{
	if (skipFadeout)
	{
		startIntoLevel(mMode, mSubMode, mLastZoneAndAct, mLastCharacters);
	}
	else
	{
		if (!mRestartingTimeAttack)
		{
			mRestartingTimeAttack = true;
			Simulation& simulation = Application::instance().getSimulation();
			simulation.getCodeExec().getLemonScriptRuntime().callFunctionByName("restartTimeAttack");
			simulation.setSpeed(simulation.getDefaultSpeed());		// Because it could be paused
		}
	}
}

void Game::startIntoCompetitionMode()
{
	mMode = Mode::COMPETITION;

	Simulation& simulation = Application::instance().getSimulation();
	simulation.resetIntoGame("EntryFunctions.competitionMode");

	startIntoGameInternal();
}

void Game::startIntoBlueSphere()
{
	mMode = Mode::BLUE_SPHERE;

	Simulation& simulation = Application::instance().getSimulation();
	simulation.resetIntoGame("EntryFunctions.blueSphereGame");

	startIntoGameInternal();
}

void Game::startIntoLevelSelect()
{
	mMode = Mode::ACT_SELECT;

	Simulation& simulation = Application::instance().getSimulation();
	simulation.resetIntoGame("EntryFunctions.levelSelect");

	startIntoGameInternal();
}

void Game::startIntoMainMenuBG()
{
	mMode = Mode::MAIN_MENU_BG;

	Simulation& simulation = Application::instance().getSimulation();
	simulation.resetIntoGame("EntryFunctions.mainMenuBG");

	startIntoGameInternal();
}

void Game::onPreUpdateFrame()
{
}

void Game::onPostUpdateFrame()
{
	EmulatorInterface& emulatorInterface = *mEmulatorInterface;

	// If code execution stopped, return to the main menu
	if (!Application::instance().getSimulation().getCodeExec().isCodeExecutionPossible())
	{
		if (mMode != Mode::UNDEFINED && mMode != Mode::MAIN_MENU_BG)
		{
			GameApp::instance().returnToMenu();
		}
	}

	// Check for invalid game mode inside simulation
	{
		const uint8 gameMode = emulatorInterface.readMemory8(0xfffff600) & 0x7f;
		bool isValidGameMode = true;
		if (isInTimeAttackMode())
		{
			// Only allowed is the main game
			isValidGameMode = (gameMode <= 0x0c);
		}

		if (!isValidGameMode)
		{
			resetCurrentMode();
			Application::instance().getSimulation().setSpeed(0.0f);
			GameApp::instance().returnToMenu();
			return;
		}
	}

	// Update skippable cutscene
	if (mSkippableCutsceneFrames > 0)
	{
		--mSkippableCutsceneFrames;
		if (mSkippableCutsceneFrames == 0)
		{
			endSkippableCutscene();
		}
		else
		{
			Simulation& simulation = Application::instance().getSimulation();
			if (mButtonYPressedDuringSkippableCutscene)
			{
				if (simulation.getSpeed() == 1.0f)
				{
					simulation.setSpeed(CUTSCENE_SKIPPING_SPEED);
					GameApp::instance().showSkippableCutsceneWindow(true);
				}
			}
			else
			{
				if (simulation.getSpeed() == CUTSCENE_SKIPPING_SPEED)
				{
					simulation.setSpeed(simulation.getDefaultSpeed());
				}
				GameApp::instance().showSkippableCutsceneWindow(false);
			}
		}
	}

	// Update player recorder
	mPlayerRecorder.onPostUpdateFrame();

	// Update ghost sync
	GameClient::instance().getGhostSync().onPostUpdateFrame();

	if (mReceivedTimeAttackFinished)
	{
		int hundreds = 0;
		std::vector<int> otherTimes;
		if (getPlayerRecorder().onTimeAttackFinish(hundreds, otherTimes))
		{
			GameApp::instance().showTimeAttackResults(hundreds, otherTimes);
		}
	}
}


bool Game::AI_enablePlayer(uint8 playerIndex, uint8 difficulty)
{
	if (playerIndex != 1 || difficulty > 2)
		return false;

	mPlayer2AI.mEnabled = true;
	mPlayer2AI.mDifficulty = difficulty;
	mPlayer2AI.mStuckFrames = 0;
	mPlayer2AI.mJumpCooldown = 0;
	mPlayer2AI.mJumpFrames = 0;
	mPlayer2AI.mHasLastPosition = false;
	return true;
}

bool Game::AI_disablePlayer(uint8 playerIndex)
{
	if (playerIndex != 1)
		return false;

	mPlayer2AI.mEnabled = false;
	mPlayer2AI.mStuckFrames = 0;
	mPlayer2AI.mJumpCooldown = 0;
	mPlayer2AI.mJumpFrames = 0;
	mPlayer2AI.mHasLastPosition = false;
	return true;
}

bool Game::AI_setDifficulty(uint8 playerIndex, uint8 difficulty)
{
	if (playerIndex != 1 || difficulty > 2)
		return false;

	mPlayer2AI.mDifficulty = difficulty;
	mPlayer2AI.mStuckFrames = 0;
	mPlayer2AI.mJumpCooldown = 0;
	mPlayer2AI.mJumpFrames = 0;
	return true;
}

bool Game::AI_isEnabled(uint8 playerIndex) const
{
	return playerIndex == 1 && mPlayer2AI.mEnabled;
}

uint8 Game::AI_getDifficulty(uint8 playerIndex) const
{
	return (playerIndex == 1) ? mPlayer2AI.mDifficulty : 0;
}

void Game::updatePlayerAI()
{
	if (!mPlayer2AI.mEnabled || mMode != Mode::NORMAL_GAME || nullptr == mEmulatorInterface)
		return;

	EmulatorInterface& emulator = *mEmulatorInterface;
	static const constexpr uint32 PLAYER1_ADDRESS = 0xffffb000;
	static const constexpr uint32 PLAYER2_ADDRESS = 0xffffb04a;
	static const constexpr uint8 FLAG_IN_AIR = 0x02;
	static const constexpr uint8 FLAG_PUSHING = 0x20;
	static const constexpr uint8 CONTROL_DISABLE_UPDATE = 0x01;

	if (!emulator.isValidMemoryRegion(PLAYER1_ADDRESS, 0x4a) ||
		!emulator.isValidMemoryRegion(PLAYER2_ADDRESS, 0x4a))
		return;

	if (emulator.readMemory32(PLAYER1_ADDRESS) == 0 || emulator.readMemory32(PLAYER2_ADDRESS) == 0)
		return;

	const uint8 player2Character = emulator.readMemory8(PLAYER2_ADDRESS + 0x38);
	if (player2Character > 2)
		return;

	const uint8 player2BaseState = emulator.readMemory8(PLAYER2_ADDRESS + 0x05);
	const uint8 player2ControlFlags = emulator.readMemory8(PLAYER2_ADDRESS + 0x2e);
	if (player2BaseState == 0x06 || player2BaseState == 0x0c || (player2ControlFlags & CONTROL_DISABLE_UPDATE) != 0)
	{
		ControlsIn::instance().injectInput(1, 0);
		mPlayer2AI.mJumpFrames = 0;
		return;
	}

	const int32 player1X = (int32)emulator.readMemory16(PLAYER1_ADDRESS + 0x10);
	const int32 player1Y = (int32)emulator.readMemory16(PLAYER1_ADDRESS + 0x14);
	const int32 player2X = (int32)emulator.readMemory16(PLAYER2_ADDRESS + 0x10);
	const int32 player2Y = (int32)emulator.readMemory16(PLAYER2_ADDRESS + 0x14);
	const int16 player1VelocityX = (int16)emulator.readMemory16(PLAYER1_ADDRESS + 0x18);
	const int16 player2VelocityX = (int16)emulator.readMemory16(PLAYER2_ADDRESS + 0x18);
	const uint8 player1Flags = emulator.readMemory8(PLAYER1_ADDRESS + 0x2a);
	const uint8 player2Flags = emulator.readMemory8(PLAYER2_ADDRESS + 0x2a);
	const uint8 player2State = emulator.readMemory8(PLAYER2_ADDRESS + 0x20);
	const uint8 player2DoubleJumpState = emulator.readMemory8(PLAYER2_ADDRESS + 0x2f);
	const uint8 player2FlightCountdown = emulator.readMemory8(PLAYER2_ADDRESS + 0x25);

	int followDistance = 44;
	int predictionFrames = 3;
	int jumpHeightThreshold = 18;
	int deadZone = 12;
	uint16 stuckLimit = 24;
	uint16 jumpCooldown = 44;
	uint16 abilityCooldown = 60;

	switch (mPlayer2AI.mDifficulty)
	{
		case 0: // Easy: slower reactions and a wider safety distance
			followDistance = 60;
			predictionFrames = 1;
			jumpHeightThreshold = 26;
			deadZone = 17;
			stuckLimit = 38;
			jumpCooldown = 68;
			abilityCooldown = 96;
			break;

		case 2: // Better: anticipates momentum and makes more frequent use of character abilities
			followDistance = 34;
			predictionFrames = 7;
			jumpHeightThreshold = 11;
			deadZone = 8;
			stuckLimit = 16;
			jumpCooldown = 32;
			abilityCooldown = 38;
			break;

		default: // Store: balanced, less aggressive following
			break;
	}

	// Aim to stay behind the leading player while moving, instead of repeatedly running into them.
	int32 targetX = player1X;
	if (player1VelocityX > 0x80)
		targetX -= followDistance;
	else if (player1VelocityX < -0x80)
		targetX += followDistance;
	targetX += ((int32)player1VelocityX * predictionFrames) / 256;

	const int16 deltaX = (int16)(targetX - player2X);
	const int16 deltaY = (int16)(player2Y - player1Y);
	const bool player2InAir = (player2Flags & FLAG_IN_AIR) != 0;
	const bool player1InAir = (player1Flags & FLAG_IN_AIR) != 0;
	const bool player2Pushing = (player2Flags & FLAG_PUSHING) != 0;
	const bool targetIsAbove = deltaY > jumpHeightThreshold;
	const bool targetIsAhead = std::abs((int)deltaX) < 176;

	if (mPlayer2AI.mJumpCooldown > 0)
		--mPlayer2AI.mJumpCooldown;
	if (mPlayer2AI.mAbilityCooldown > 0)
		--mPlayer2AI.mAbilityCooldown;

	uint16 buttons = 0;

	// Small dead zone plus velocity-aware braking helps avoid left/right oscillation.
	if (deltaX > deadZone && player2VelocityX < 0x500)
		buttons |= (uint16)ControlsIn::Button::RIGHT;
	else if (deltaX < -deadZone && player2VelocityX > -0x500)
		buttons |= (uint16)ControlsIn::Button::LEFT;

	if (mPlayer2AI.mHasLastPosition && !player2InAir &&
		std::abs((int)deltaX) > followDistance && std::abs(player2X - mPlayer2AI.mLastX) <= 1)
	{
		if (mPlayer2AI.mStuckFrames < 600)
			++mPlayer2AI.mStuckFrames;
	}
	else if (std::abs((int)deltaX) <= followDistance / 2 || (player2InAir && !player2Pushing))
	{
		mPlayer2AI.mStuckFrames = 0;
	}
	else if (mPlayer2AI.mStuckFrames > 0)
	{
		--mPlayer2AI.mStuckFrames;
	}
	mPlayer2AI.mLastX = player2X;
	mPlayer2AI.mHasLastPosition = true;

	const bool shouldJump = !player2InAir && targetIsAhead &&
		(targetIsAbove || (player1InAir && std::abs((int)deltaX) > 30) || mPlayer2AI.mStuckFrames >= stuckLimit);
	if (shouldJump && mPlayer2AI.mJumpCooldown == 0)
	{
		mPlayer2AI.mJumpFrames = 2;
		mPlayer2AI.mJumpCooldown = jumpCooldown;
		mPlayer2AI.mStuckFrames = 0;
	}

	// Characters have different mid-air actions. Use the same input path as a real second controller.
	const bool tailsFlying = (player2Character == 1 && player2State >= 0x20 && player2State <= 0x24);
	if (player2InAir && targetIsAhead && targetIsAbove && player2DoubleJumpState == 0 &&
		(player2Character == 1 || player2Character == 2) && mPlayer2AI.mAbilityCooldown == 0)
	{
		// Tails starts flight; Knuckles starts a glide when jump is pressed again in mid-air.
		mPlayer2AI.mJumpFrames = 1;
		mPlayer2AI.mAbilityCooldown = abilityCooldown;
	}

	if (tailsFlying && targetIsAbove && player2FlightCountdown > 0)
	{
		// Tails uses Up to climb while flying; short jump taps give an additional lift impulse.
		buttons |= (uint16)ControlsIn::Button::UP;
		if (mPlayer2AI.mDifficulty > 0 && mPlayer2AI.mAbilityCooldown == 0 && deltaY > 36)
		{
			mPlayer2AI.mJumpFrames = 1;
			mPlayer2AI.mAbilityCooldown = abilityCooldown;
		}
	}

	if (mPlayer2AI.mJumpFrames > 0)
	{
		buttons |= (uint16)ControlsIn::Button::A;
		--mPlayer2AI.mJumpFrames;
	}

	ControlsIn::instance().injectInput(1, buttons);
}
void Game::onUpdateControls()
{
	updatePlayerAI();
	if (mSkippableCutsceneFrames > 0 || mButtonYPressedDuringSkippableCutscene)	// Last check makes sure we'll ignore the press until it gets released
	{
		// Block input to the game
		mButtonYPressedDuringSkippableCutscene = ControlsIn::instance().getGamepad(0).isPressed(ControlsIn::Button::Y);
		if (mButtonYPressedDuringSkippableCutscene)
		{
			ControlsIn::instance().injectEmptyInputs();
		}
	}
}

void Game::updateSpecialInput(float timeElapsed)
{
	// In time attack mode: Restart if holding Y button for a while
	bool isCharging = false;
	if (isInTimeAttackMode())
	{
		if (Application::instance().getSimulation().getSpeed() > 0.0f)	// Not in pause
		{
			const InputManager::Control& buttonY = InputManager::instance().getController(0).Y;
			if (buttonY.isPressed())
			{
				if (buttonY.justPressed())
				{
					// Start charging
					isCharging = true;
					mTimeAttackRestartCharge = 0.0f;
				}
				else
				{
					// Keep charging if already start, otherwise ignore the button
					isCharging = mTimeAttackRestartCharging;
				}
			}
		}
	}

	if (isCharging)
	{
		if (ConfigurationImpl::instance().mInstantTimeAttackRestart)
		{
			// Restart now
			mTimeAttackRestartCharge = 0.0f;
			restartTimeAttack(false);
			isCharging = false;
		}
		else
		{
			mTimeAttackRestartCharge += timeElapsed / 0.5f;
			if (mTimeAttackRestartCharge >= 1.0f)
			{
				// Restart now
				mTimeAttackRestartCharge = 1.0f;
				restartTimeAttack(true);
				isCharging = false;
			}
		}
	}
	else if (mTimeAttackRestartCharge > 0.0f)
	{
		mTimeAttackRestartCharge = std::max(0.0f, mTimeAttackRestartCharge - timeElapsed / 0.2f);
	}
	mTimeAttackRestartCharging = isCharging;

	// Update white overlay
	Application::instance().getGameView().setWhiteOverlayAlpha(mTimeAttackRestartCharge);
}

void Game::onActiveModsChanged()
{
	checkActiveModsUsedFeatures();
	mDynamicSprites.updateSpriteRedirects();
}

bool Game::shouldPauseOnFocusLoss() const
{
	return (GameApp::hasInstance() && Application::instance().getSimulation().isRunning() && Application::instance().getSimulation().getSpeed() > 0.0f && !isInMainMenuMode());
}

void Game::fillDebugVisualization(Bitmap& bitmap, int& mode)
{
	mode = mode % 2;
	static Bitmap textBitmap;

	const Vec2i cameraPosition = VideoOut::instance().getInterpolatedWorldSpaceOffset();
	const int32 cameraX = cameraPosition.x;
	const int32 cameraY = cameraPosition.y;
	const int32 cameraTileX = cameraX / 16;
	const int32 cameraTileY = cameraY / 16;

	const int32 minX = cameraTileX;
	const int32 maxX = cameraTileX + bitmap.getWidth() / 16;
	const int32 minY = cameraTileY;
	const int32 maxY = cameraTileY + bitmap.getHeight() / 16;

	const uint16 filterByCharacterPath = (3 << mEmulatorInterface->readMemory8(0xffffb046));

	for (int32 y = minY; y <= maxY; ++y)
	{
		for (int32 x = minX; x <= maxX; ++x)
		{
			const int32 screenX = x*16 - cameraX;
			const int32 screenY = y*16 - cameraY;

			// Access the right chunk
			const uint16 chunkX = (x / 8);
			const uint16 chunkY = (y / 8) & 0x1f;
			uint32 address = mEmulatorInterface->readMemory16(0xffff8008 + chunkY * 4) + chunkX;
			const uint16 chunkType = mEmulatorInterface->readMemory8(0xffff0000 + address);

			// Access tile info
			address = mEmulatorInterface->readMemory16(0x00f02a + chunkType * 2);
			address += ((x % 8) + (y % 8) * 8) * 2;
			const uint16 tile = mEmulatorInterface->readMemory16(0xffff0000 + address);
			const uint8 tileForm = mEmulatorInterface->readMemory8(mEmulatorInterface->readMemory32(0xfffff796) + (tile & 0x03ff) * 2);

			if ((tile & 0xf000) != 0 && tileForm != 0)
			{
				Color baseColor;
				uint8 angle;
				if (mode == 1)	// Angle is only relevant in mode 1
				{
					angle = mEmulatorInterface->readMemory8(0x096000 + tileForm);
					if (tile & 0x0400)	// Flip horizontally
						angle = 0x100 - angle;
					if (tile & 0x0800)	// Flip vertically
						angle = 0x80 - angle;

					baseColor.setFromHSL(Vec3f((float)angle / 256.0f * 360.0f, 1.0f, 0.5f));
					baseColor.a = 0.7f;
				}

				for (int32 iy = 0; iy < 16; ++iy)
				{
					const int32 py = (screenY + iy);
					if (py < 0 || py >= bitmap.getHeight())
						continue;

					for (int32 ix = 0; ix < 16; ++ix)
					{
						const int32 px = (screenX + ix);
						if (px < 0 || px >= bitmap.getWidth())
							continue;

						bool pixelVisible = false;

					#if 1
						// Vertical
						const uint16 offset = (tile & 0x0400) ? (15 - ix) : ix;
						int8 indent = (int8)mEmulatorInterface->readMemory8(0x096100 + (tileForm * 0x10) + offset);
						if (indent != 0)
						{
							if (tile & 0x0800)
								indent = -indent;

							if (indent > 0)
							{
								pixelVisible = ((signed)(15 - iy) < indent);
							}
							else
							{
								pixelVisible = ((signed)iy < -indent);
							}
						}
					#else
						// Horizontal
						const uint16 offset = (tile & 0x0800) ? (15 - iy) : iy;
						int8 indent = (int8)mEmulatorInterface->readMemory8(0x097100 + (tileForm * 0x10) + offset);
						if (indent != 0)
						{
							if (tile & 0x0400)
								indent = -indent;

							if (indent > 0)
							{
								pixelVisible = ((signed)(15 - ix) < indent);
							}
							else
							{
								pixelVisible = ((signed)ix < -indent);
							}
						}
					#endif

						uint32& dst = *bitmap.getPixelPointer(px, py);
						switch (mode)
						{
							case 0:
							{
								if (pixelVisible)
								{
									const bool isSolidAbove = (tile & 0x5000) != 0;		// Solid from above
									const bool isSolidOther = (tile & 0xa000) != 0;		// Solid from left/right/below
									const bool isPath1 = (tile & 0x3000) != 0;
									const bool isPath2 = (tile & 0xc000) != 0;

									dst = ((tile & filterByCharacterPath) != 0) ? 0xc0000000 : 0x50000000;

									if (!isPath1 && (ix + iy) & 0x04)	dst = 0x40000000;
									if (!isPath2 && (ix - iy) & 0x04)	dst = 0x40000000;
									if (isSolidAbove)	dst += 0xff00ff;
									if (isSolidOther)	dst += 0x00ff00;
								}
								break;
							}

							case 1:
							{
								dst = baseColor.getABGR32();
								if (pixelVisible)
								{
									if (ix == 0x0f || iy == 0x0f)
										dst -= (dst & 0xf8f8f8) >> 3;
								}
								else
								{
									dst = ((dst & 0xfc000000) >> 2) | (dst & 0xffffff);
								}
								break;
							}
						}
					}
				}

				if (mode == 1)
				{
					Vec2i dummy;
					global::mSmallfont.printBitmap(textBitmap, dummy, Recti(0, 0, 16, 16), rmx::hexString(angle, 2, ""));

					Blitter::Options blitterOptions;
					blitterOptions.mBlendMode = BlendMode::ALPHA;

					static Blitter blitter;
					blitter.blitSprite(Blitter::OutputWrapper(bitmap), Blitter::SpriteWrapper(textBitmap, Vec2i()), Vec2i(screenX+4, screenY+5), blitterOptions);
				}
			}
		}
	}
}

void Game::onGameRecordingHeaderLoaded(const std::string& buildString, const std::vector<uint8>& buffer)
{
	// Switch to using the alternative set of settings
	ConfigurationImpl::instance().mActiveGameSettings = &ConfigurationImpl::instance().mAlternativeGameSettings;

	const std::unordered_map<uint32, SharedDatabase::Setting>& settings = SharedDatabase::getSettings();
	VectorBinarySerializer serializer(true, buffer);
	const size_t numSettings = serializer.read<uint32>();
	for (size_t i = 0; i < numSettings; ++i)
	{
		const uint32 settingId = serializer.read<uint32>();
		const uint32 value = serializer.read<uint32>();
		ConfigurationImpl::instance().mActiveGameSettings->setValue(settingId, value);
	}
}

void Game::onGameRecordingHeaderSave(std::vector<uint8>& buffer)
{
	std::vector<const SharedDatabase::Setting*> relevantSettings;
	{
		relevantSettings.reserve(32);
		const std::unordered_map<uint32, SharedDatabase::Setting>& settings = SharedDatabase::getSettings();
		for (const auto& pair : settings)
		{
			const SharedDatabase::Setting& setting = pair.second;
			if (!setting.mPurelyVisual)
				relevantSettings.push_back(&setting);
		}
	}

	VectorBinarySerializer serializer(false, buffer);
	serializer.writeAs<uint32>(relevantSettings.size());
	for (const SharedDatabase::Setting* setting : relevantSettings)
	{
		const uint32 value = ConfigurationImpl::instance().mLocalGameSettings.getValue(setting->mSettingId);
		serializer.writeAs<uint32>(setting->mSettingId);
		serializer.write(value);
	}
}

void Game::checkActiveModsUsedFeatures()
{
	// Update number of players depending on the three / four player mod feature
	const bool usesThreePlayers = ModManager::instance().anyActiveModUsesFeature(rmx::constMurmur2_64("ThreePlayers"));
	const bool usesFourPlayers = ModManager::instance().anyActiveModUsesFeature(rmx::constMurmur2_64("FourPlayers"));
	Configuration::instance().mNumPlayers = usesFourPlayers ? 4 : usesThreePlayers ? 3 : 2;
}

void Game::startIntoGameInternal()
{
	// Setup defaults -- these should not get used outside of Time Attack anyway
	mLastZoneAndAct = 0;
	mLastCharacters = 0;
	mReceivedTimeAttackFinished = false;
	mSkippableCutsceneFrames = 0;

	Simulation& simulation = Application::instance().getSimulation();
	simulation.setRunning(true);
	simulation.setSpeed(simulation.getDefaultSpeed());

	// Enforce fixed simulation frequency in Time Attack and for the Main Menu background
	if (isInTimeAttackMode() || isInMainMenuMode())
		simulation.setSimulationFrequencyOverride(60.0f);
	else
		simulation.disableSimulationFrequencyOverride();

	setSetting(SharedDatabase::Setting::SETTING_KNUCKLES_AND_TAILS, false);		// Not queried by scripts at all, but it can't hurt to set it to false nevertheless

	SharedDatabase::resetAchievementValues();

	if (!isInMainMenuMode())
	{
		AudioOut::instance().moveMenuMusicToIngame();	// Needed only for the data select music to continue from main menu to data select
		AudioOut::instance().resumeSoundContext(AudioOut::CONTEXT_INGAME + AudioOut::CONTEXT_MUSIC);
		AudioOut::instance().resumeSoundContext(AudioOut::CONTEXT_INGAME + AudioOut::CONTEXT_SOUND);
	}

	mPlayerRecorder.reset();
	GameApp::instance().enableStillImageBlur(false);

	mTimeoutUntilDiscordRefresh = 0.0f;
}

uint32 Game::useSetting(uint32 settingId)
{
	return getSetting(settingId, false);
}

int32 Game::getAchievementValue(uint32 achievementId)
{
	SharedDatabase::Achievement* achievement = SharedDatabase::getAchievement(achievementId);
	return (nullptr == achievement) ? 0 : achievement->mValue;
}

void Game::setAchievementValue(uint32 achievementId, int32 value)
{
	SharedDatabase::Achievement* achievement = SharedDatabase::getAchievement(achievementId);
	if (nullptr != achievement)
	{
		achievement->mValue = value;
	}
}

bool Game::isAchievementComplete(uint32 achievementId)
{
	return (mPlayerProgress.mAchievements.getAchievementState(achievementId) != 0);
}

void Game::setAchievementComplete(uint32 achievementId)
{
	// Can't affect achievements in debug mode (except if dev mode is active)
	const bool hasDebugModeActive = getSetting(SharedDatabase::Setting::SETTING_DEBUG_MODE, true) != 0;
	if (hasDebugModeActive && !EngineMain::getDelegate().useDeveloperFeatures())
		return;

	if (mPlayerProgress.mAchievements.getAchievementState(achievementId) == 0)
	{
		mPlayerProgress.mAchievements.mAchievementStates[achievementId] = 1;
		SharedDatabase::Achievement* achievement = SharedDatabase::getAchievement(achievementId);
		if (nullptr != achievement)
		{
			GameApp::instance().showUnlockedWindow(SecretUnlockedWindow::EntryType::ACHIEVEMENT, "Achievement complete", achievement->mName);
		}
		else
		{
			RMX_ERROR("Achievement not found", );
		}

		checkForUnlockedSecrets(false);
		mPlayerProgress.save();
	}
}

bool Game::isSecretUnlocked(uint32 secretId)
{
	return mPlayerProgress.mUnlocks.isSecretUnlocked(secretId);
}

void Game::setSecretUnlocked(uint32 secretId)
{
	SharedDatabase::Secret* secret = SharedDatabase::getSecret(secretId);
	RMX_CHECK(nullptr != secret, "Secret with ID " << secretId << " not found", return);

	if (!mPlayerProgress.mUnlocks.isSecretUnlocked(secretId))
	{
		mPlayerProgress.mUnlocks.setSecretUnlocked(secretId);
		const char* text = (secret->mType == SharedDatabase::Secret::SECRET_DOOMSDAY_ZONE) ? "Unlocked in Act Select" : secret->mHiddenUntilUnlocked ? "Found hidden secret!" : "Secret unlocked!";
		GameApp::instance().showUnlockedWindow(SecretUnlockedWindow::EntryType::SECRET, text, secret->mName);
		mPlayerProgress.save();
	}
}

void Game::triggerRestart()
{
	mRestartTriggered = true;
}

void Game::onGamePause(uint8 canRestart)
{
	GameApp::instance().onGamePaused(canRestart != 0);
}

void Game::allowRestartInGamePause(uint8 canRestart)
{
	mAllowRestartInGamePause = (canRestart != 0);
}

void Game::onLevelStart()
{
	mRestartingTimeAttack = false;
}

void Game::onZoneActCompleted(uint16 zoneAndAct)
{
	const uint8 bitNumber = (zoneAndAct >> 7) + (zoneAndAct & 1);
	const uint32 bitValue = (1 << bitNumber);
	const uint8 character = clamp(mLastCharacters, 1, 3) - 1;

	mPlayerProgress.mUnlocks.mFinishedZoneAct |= bitValue;
	mPlayerProgress.mUnlocks.mFinishedZoneActByCharacter[character] |= bitValue;
	mPlayerProgress.save();
}

uint16 Game::onTriggerNextZone(uint16 zoneAndAct)
{
	return zoneAndAct;
}

uint16 Game::onFadedOutLoadingZone(uint16 zoneAndAct)
{
	return zoneAndAct;
}

bool Game::onCharacterDied(uint8 playerIndex)
{
	// Death in time attack means level restart
	if (isInTimeAttackMode())
	{
		if (mReceivedTimeAttackFinished)
		{
			// No death allowed!
			return false;
		}

		Application::instance().getSimulation().getCodeExec().getLemonScriptRuntime().callFunctionByName("restartTimeAttack");
	}
	return true;
}

void Game::returnToMainMenu()
{
	mReturnToMenuTriggered = true;

	// Do not restart data select music
	if (AudioOut::instance().isPlayingAudioKey(0x2f))
	{
		AudioOut::instance().moveIngameMusicToMenu();
	}
	else
	{
		// Do a quick fade-out of the music (especially for transition from Blue Sphere mode and Competition Mode)
		AudioOut::instance().fadeOutChannel(0, 0.15f);
	}

	mTimeoutUntilDiscordRefresh = 0.0f;
}

void Game::openOptionsMenu()
{
	GameApp::instance().openOptionsMenuInGame();
}

bool Game::onTimeAttackFinish()
{
	if (!isInTimeAttackMode() || mReceivedTimeAttackFinished)
		return false;

	mReceivedTimeAttackFinished = true;
	return true;
}

void Game::changePlanePatternRectAtex(uint16 px, uint16 py, uint16 width, uint16 height, uint8 planeIndex, uint8 atex)
{
	s3air::changePlanePatternRectAtex(*mEmulatorInterface, px, py, width, height, planeIndex, atex);
}

void Game::setupBlueSpheresGroundSprites()
{
	mBlueSpheresRendering.createSprites(VideoOut::instance().getScreenSize());
}

void Game::writeBlueSpheresData(uint32 targetAddress, uint32 sourceAddress, uint16 px, uint16 py, uint8 rotation)
{
	mBlueSpheresRendering.writeVisibleSpheresData(targetAddress, sourceAddress, px, py, rotation, *mEmulatorInterface);
}

void Game::startSkippableCutscene()
{
	mSkippableCutsceneFrames = 5 * 60 * 60;		// Limit cutscene length to five minutes
}

void Game::endSkippableCutscene()
{
	mSkippableCutsceneFrames = 0;
	mButtonYPressedDuringSkippableCutscene = false;

	// Back to normal
	Simulation& simulation = Application::instance().getSimulation();
	if (simulation.getSpeed() == CUTSCENE_SKIPPING_SPEED)
		simulation.setSpeed(simulation.getDefaultSpeed());

	GameApp::instance().showSkippableCutsceneWindow(false);
}

bool Game::isInSkippableCutscene()
{
	return mSkippableCutsceneFrames > 0;
}
