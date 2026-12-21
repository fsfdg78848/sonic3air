/*
*	Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
*	Copyright (C) 2017-2026 by Eukaryot
*
*	Published under the GNU GPLv3 open source software license, see license.txt
*	or https://www.gnu.org/licenses/gpl-3.0.en.html
*/

#pragma once

#include "sonic3air/menu/GameMenuBase.h"
#include "oxygen/drawing/DrawerTexture.h"

#include <string>

class MenuBackground;


class MainMenu : public GameMenuBase
{
public:
	MainMenu(MenuBackground& menuBackground);
	~MainMenu();

	virtual BaseState getBaseState() const override;
	virtual void setBaseState(BaseState baseState) override;
	virtual void onFadeIn() override;
	virtual bool canBeRemoved() override;

	virtual void initialize() override;
	virtual void deinitialize() override;
	virtual void keyboard(const rmx::KeyboardEvent& ev) override;
	virtual void update(float timeElapsed) override;
	virtual void render() override;

private:
	enum class State
	{
		INACTIVE,
		APPEAR,
		SHOW,
		FADE_TO_TITLESCREEN,
		FADE_TO_DATASELECT,
		FADE_TO_ACTSELECT,
		FADE_TO_SUBMENU,
		FADE_TO_EXIT
	};

private:
	void triggerStartNormalGame();
	void triggerStartActSelect();
	void startNormalGame();
	void openActSelectMenu();
	void openTimeAttack();
	void openOptions();
	void openExtras();
	void openMods();
	void exitGame();

#if defined(PLATFORM_ANDROID)
	void importRSDKDataPack();
	void updateRSDKDataImport();
#endif

private:
	MenuBackground* mMenuBackground = nullptr;
	GameMenuEntries mMenuEntries;

	State mState = State::INACTIVE;

	float mMenuAnimationTime = 0.0f;

#if defined(PLATFORM_ANDROID)
	std::string mRSDKImportMessage;
	DrawerTexture mRSDKv4TitleTexture;
	bool mRSDKv4TitleTextureAttempted = false;
	bool mRSDKv4TitleTextureLoaded = false;
#endif
};
