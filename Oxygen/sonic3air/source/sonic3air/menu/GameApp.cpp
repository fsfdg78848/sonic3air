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
#if defined(PLATFORM_ANDROID)
	#include "oxygen/platform/android/AndroidJavaInterface.h"
#endif
#include "oxygen/helper/FileHelper.h"
#include "oxygen/drawing/Drawer.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <sstream>
#include <cstdlib>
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

#if defined(PLATFORM_ANDROID)
	struct RSDKv4ModelUV
	{
		float u = 0.0f;
		float v = 0.0f;
	};

	struct RSDKv4ModelVertex
	{
		float x = 0.0f;
		float y = 0.0f;
		float z = 0.0f;
		float nx = 0.0f;
		float ny = 0.0f;
		float nz = 0.0f;
	};

	struct RSDKv4Model
	{
		std::vector<RSDKv4ModelUV> mUVs;
		std::vector<uint16> mIndices;
		std::vector<RSDKv4ModelVertex> mStaticVertices;
		std::vector<RSDKv4ModelVertex> mFrames;
		uint16 mFrameCount = 0;

		bool load(const std::wstring& path)
		{
			mUVs.clear();
			mIndices.clear();
			mStaticVertices.clear();
			mFrames.clear();
			mFrameCount = 0;

			std::vector<uint8> data;
			if (!FTX::FileSystem->readFile(path, data) || data.size() < 10 ||
				data[0] != 'R' || data[1] != '3' || data[2] != 'D' || data[3] != 0)
				return false;

			size_t offset = 4;
			auto readU16 = [&]() -> uint16
			{
				if (offset + 2 > data.size())
					return 0;
				const uint16 value = (uint16)data[offset] | ((uint16)data[offset + 1] << 8);
				offset += 2;
				return value;
			};
			auto readFloat = [&](float& value) -> bool
			{
				if (offset + 4 > data.size())
					return false;
				const uint32 bits = (uint32)data[offset] | ((uint32)data[offset + 1] << 8) |
					((uint32)data[offset + 2] << 16) | ((uint32)data[offset + 3] << 24);
				std::memcpy(&value, &bits, sizeof(float));
				offset += 4;
				return std::isfinite(value) && std::abs(value) < 1000000.0f;
			};
			auto readVertex = [&](RSDKv4ModelVertex& vertex) -> bool
			{
				return readFloat(vertex.x) && readFloat(vertex.y) && readFloat(vertex.z) &&
					readFloat(vertex.nx) && readFloat(vertex.ny) && readFloat(vertex.nz);
			};

			const uint16 vertexCount = readU16();
			if (vertexCount == 0 || vertexCount > 0x4000)
				return false;
			mUVs.resize(vertexCount);
			for (RSDKv4ModelUV& uv : mUVs)
			{
				if (!readFloat(uv.u) || !readFloat(uv.v))
					return false;
			}

			const uint16 triangleCount = readU16();
			if (triangleCount == 0 || triangleCount > 0x8000 ||
				offset + (size_t)triangleCount * 6 + 2 > data.size())
				return false;
			mIndices.resize((size_t)triangleCount * 3);
			for (size_t i = 0; i < mIndices.size(); i += 3)
			{
				const uint16 a = readU16();
				const uint16 b = readU16();
				const uint16 c = readU16();
				if (offset > data.size() || a >= vertexCount || b >= vertexCount || c >= vertexCount)
					return false;
				mIndices[i + 0] = c;
				mIndices[i + 1] = b;
				mIndices[i + 2] = a;
			}

			const uint16 storedFrameCount = readU16();
			if (storedFrameCount > 256)
				return false;
			mFrameCount = std::max<uint16>(1, storedFrameCount);
			if (storedFrameCount <= 1)
			{
				if (offset + (size_t)vertexCount * 24 > data.size())
					return false;
				mStaticVertices.resize(vertexCount);
				for (RSDKv4ModelVertex& vertex : mStaticVertices)
				{
					if (!readVertex(vertex))
						return false;
				}
			}
			else
			{
				const size_t count = (size_t)mFrameCount * vertexCount;
				if (count > 0x400000 || offset + count * 24 > data.size())
					return false;
				mFrames.resize(count);
				for (RSDKv4ModelVertex& vertex : mFrames)
				{
					if (!readVertex(vertex))
						return false;
				}
			}
			return true;
		}
	};


	class RSDKv4BitmapFont
	{
	public:
		struct Glyph
		{
			int x = 0, y = 0, width = 0, height = 0;
			int xOffset = 0, yOffset = 0, xAdvance = 0;
		};

		bool load(const std::wstring& basePath)
		{
			clear();
			std::vector<uint8> data;
			if (!FTX::FileSystem->readFile(basePath + L".fnt", data) || data.empty())
				return false;

			if (!FileHelper::loadTexture(mAtlas, basePath + L"@1x.png", false) &&
				!FileHelper::loadTexture(mAtlas, basePath + L".png", false))
			{
				clear();
				return false;
			}

			const std::string source(data.begin(), data.end());
			std::istringstream input(source);
			std::string line;
			while (std::getline(input, line))
			{
				std::istringstream row(line);
				std::string section;
				row >> section;
				if (section.empty())
					continue;

				std::unordered_map<std::string, int> values;
				auto getValue = [&values](const char* key, int fallback) -> int
				{
					const auto it = values.find(key);
					return (it != values.end()) ? it->second : fallback;
				};
				std::string token;
				while (row >> token)
				{
					const size_t equal = token.find('=');
					if (equal == std::string::npos || equal + 1 >= token.size())
						continue;
					char* end = nullptr;
					const long value = std::strtol(token.c_str() + equal + 1, &end, 10);
					if (end != token.c_str() + equal + 1)
						values[token.substr(0, equal)] = (int)value;
				}

				if (section == "common")
				{
					mBase = getValue("base", 0);
					mLineHeight = getValue("lineHeight", 0);
				}
				else if (section == "char")
				{
					const int id = getValue("id", -1);
					if (id < 0 || id > 0x10ffff)
						continue;
					Glyph glyph;
					glyph.x = getValue("x", 0);
					glyph.y = getValue("y", 0);
					glyph.width = getValue("width", 0);
					glyph.height = getValue("height", 0);
					glyph.xOffset = getValue("xoffset", 0);
					glyph.yOffset = getValue("yoffset", 0);
					glyph.xAdvance = getValue("xadvance", 0);
					mGlyphs[id] = glyph;
				}
			}

			if (mBase <= 0 || mLineHeight <= 0 || mGlyphs.empty())
			{
				clear();
				return false;
			}
			return true;
		}

		void clear()
		{
			mAtlas.clearBitmap();
			mGlyphs.clear();
			mBase = 0;
			mLineHeight = 0;
		}

		bool isLoaded() const
		{
			return mAtlas.isValid() && mBase > 0 && !mGlyphs.empty();
		}

		float getTextWidth(std::string_view text, float scale) const
		{
			float width = 0.0f;
			for (unsigned char character : text)
			{
				const auto it = mGlyphs.find((uint32)character);
				if (it != mGlyphs.end())
					width += (float)it->second.xAdvance * scale;
			}
			return width;
		}

		void drawText(Drawer& drawer, const Vec2i& viewportPos, float viewportScaleX, float viewportScaleY,
			std::string_view text, float anchorX, float baselineY, float scale, float alpha)
		{
			if (!isLoaded() || alpha <= 0.0f)
				return;

			float cursorX = anchorX - getTextWidth(text, scale) * 0.5f;
			const float baseline = (float)mBase * scale + baselineY;
			drawer.setBlendMode(BlendMode::ALPHA);
			for (unsigned char character : text)
			{
				const auto it = mGlyphs.find((uint32)character);
				if (it == mGlyphs.end())
					continue;

				const Glyph& glyph = it->second;
				if (glyph.width > 0 && glyph.height > 0)
				{
					const float glyphX = cursorX + (float)glyph.xOffset * scale;
					const float glyphTop = baseline - (float)glyph.yOffset * scale;
					const float x = (float)viewportPos.x + (212.0f + glyphX) * viewportScaleX;
					const float y = (float)viewportPos.y + (120.0f - glyphTop) * viewportScaleY;
					const float width = (float)glyph.width * scale * viewportScaleX;
					const float height = (float)glyph.height * scale * viewportScaleY;
					drawer.drawRect(Rectf(x, y, width, height), mAtlas,
						Recti(glyph.x, glyph.y, glyph.width, glyph.height), Color(1.0f, 1.0f, 1.0f, alpha));
				}
				cursorX += (float)glyph.xAdvance * scale;
			}
		}

	private:
		DrawerTexture mAtlas;
		std::unordered_map<uint32, Glyph> mGlyphs;
		int mBase = 0;
		int mLineHeight = 0;
	};

	class RSDKv4TitleIntro
	{
	public:
		bool initialize()
		{
			clear();
			mHeadingFont.load(L"RSDKv4/Data/Game/Menu/Heading_EN");
			if (!FileHelper::loadTexture(mIntroTexture, L"RSDKv4/Data/Game/Menu/Intro.png", false) ||
				!FileHelper::loadTexture(mLogoTexture, L"RSDKv4/Data/Game/Menu/SonicLogo.png", false) ||
				!mIntroMesh.load(L"RSDKv4/Data/Game/Models/Intro.bin"))
			{
				clear();
				return false;
			}

			if (!tryPackage(L"RSDKv4/Data/Game/Models/Package_US.png", L"RSDKv4/Data/Game/Models/Box.bin", L"RSDKv4/Data/Game/Models/Cartridge.bin") &&
				!tryPackage(L"RSDKv4/Data/Game/Models/Package_EU.png", L"RSDKv4/Data/Game/Models/Box.bin", L"RSDKv4/Data/Game/Models/Cartridge.bin") &&
				!tryPackage(L"RSDKv4/Data/Game/Models/Package_JP.png", L"RSDKv4/Data/Game/Models/JPBox.bin", L"RSDKv4/Data/Game/Models/JPCartridge.bin"))
			{
				clear();
				return false;
			}

			mPhase = Phase::ENTER_INTRO;
			mIntroFrame = 0.0f;
			mBoxFrame = 16.0f;
			mPackageScale = 0.0f;
			mPackageX = 0.0f;
			mPackageY = 0.0f;
			mLogoAlpha = 0.0f;
			mSkipButtonAlpha = 0.0f;
			mFadeRectAlpha = 0.0f;
			mRectY = 160.0f;
			mIntroOverlayAlpha = 320.0f;
			mRotationY = 0.0f;
			mRotationZ = -1.57079632679f;
			mMatrixY = 0.0f;
			mMatrixZ = 200.0f;
			mYVelocity = 0.0f;
			mRectYVelocity = 0.0f;
			mSelectionDisabled = false;
			mStopMusicRequested = false;
			mTime = 0.0f;
			mPromptBlinkTime = 0.0f;
			return true;
		}

		void clear()
		{
			mIntroTexture.clearBitmap();
			mPackageTexture.clearBitmap();
			mLogoTexture.clearBitmap();
			mHeadingFont.clear();
			mIntroMesh = RSDKv4Model();
			mPackageMesh = RSDKv4Model();
			mCartridgeMesh = RSDKv4Model();
			mPhase = Phase::ENTER_INTRO;
			mIntroFrame = 0.0f;
			mBoxFrame = 16.0f;
			mPackageScale = 0.0f;
			mPackageX = 0.0f;
			mPackageY = 0.0f;
			mLogoAlpha = 0.0f;
			mSkipButtonAlpha = 0.0f;
			mFadeRectAlpha = 0.0f;
			mRectY = 160.0f;
			mIntroOverlayAlpha = 320.0f;
			mRotationY = 0.0f;
			mRotationZ = -1.57079632679f;
			mMatrixY = 0.0f;
			mMatrixZ = 200.0f;
			mYVelocity = 0.0f;
			mRectYVelocity = 0.0f;
			mSelectionDisabled = false;
			mStopMusicRequested = false;
			mTime = 0.0f;
			mPromptBlinkTime = 0.0f;
		}

		bool update(float dt, bool pressed)
		{
			dt = std::min(std::max(dt, 0.0f), 0.05f);
			if (dt <= 0.0f)
				return false;

			mTime += dt;
			switch (mPhase)
			{
				case Phase::ENTER_INTRO:
					advanceIntro(dt);
					mIntroOverlayAlpha -= 300.0f * dt;
					if (mIntroOverlayAlpha < -320.0f)
						mPhase = Phase::INTRO;
					if (pressed)
						jumpToTitle();
					break;

				case Phase::INTRO:
					advanceIntro(dt);
					if (mIntroFrame > 26.0f)
						mPhase = Phase::ENTER_PACKAGE;
					if (pressed)
						jumpToTitle();
					break;

				case Phase::ENTER_PACKAGE:
					advanceIntro(dt);
					mRectY = std::max(-48.0f, mRectY - 300.0f * dt);
					mPackageScale = std::min(1.0f, mPackageScale + 0.75f * dt);
					mRotationY += dt;
					if (mPackageScale >= 1.0f)
					{
						mPhase = Phase::TITLE;
						mPackageX = 0.0f;
					}
					if (pressed)
						jumpToTitle();
					break;

				case Phase::TITLE:
					mRotationY += dt;
					if (mRotationY > 1.57079632679f)
						mRotationY -= 1.57079632679f;

					if (mPackageX <= -96.0f)
					{
						if (mLogoAlpha < 256.0f)
							mLogoAlpha = std::min(256.0f, mLogoAlpha + 480.0f * dt);
						if (pressed && !mSelectionDisabled && mLogoAlpha >= 256.0f)
						{
							mPhase = Phase::EXIT_TITLE;
							mIntroOverlayAlpha = 0.0f;
							mStopMusicRequested = true;
						}
						else if (!pressed)
						{
							mSelectionDisabled = false;
						}
					}
					else
					{
						const float divisor = std::max(1.0f, dt * 60.0f * 16.0f);
						mPackageX += (-97.0f - mPackageX) / divisor;
					}

					if (mSkipButtonAlpha > 0.0f)
						mSkipButtonAlpha = std::max(0.0f, mSkipButtonAlpha - 480.0f * dt);
					if (mFadeRectAlpha > 0.0f)
						mFadeRectAlpha = std::max(0.0f, mFadeRectAlpha - 1920.0f * dt);
					break;

				case Phase::EXIT_TITLE:
				{
					const float speed = std::max(0.05f, 60.0f * dt * 1.125f);
					mPackageX /= speed;
					mRotationY /= speed;
					mLogoAlpha = std::max(0.0f, mLogoAlpha - 480.0f * dt);
					mIntroOverlayAlpha += dt;
					if (mIntroOverlayAlpha > 1.0f)
					{
						mPhase = Phase::EXIT;
						mBoxFrame = 16.0f;
						mRectYVelocity = 4.0f;
						mYVelocity = 0.0f;
						mPackageY = 0.0f;
						mMatrixY = 0.0f;
						mMatrixZ = 200.0f;
						mRotationZ = -1.57079632679f;
					}
					break;
				}

				case Phase::EXIT:
				{
					mBoxFrame = std::max(4.0f, mBoxFrame - 16.0f * dt);
					const float speed1 = 60.0f * dt;
					const float speed2 = 0.125f * speed1;
					mRectYVelocity = (mRectYVelocity - speed2) - speed2;
					mRectY += speed1 * (mRectYVelocity - speed2);

					if (mBoxFrame <= 7.0f)
					{
						if (mRotationY < 1.0f)
							mRotationY += dt;
						mYVelocity = (mYVelocity - speed2) - speed2;
						mPackageY += speed1 * (mYVelocity - speed2);
						const float safeSpeed = std::max(0.01f, speed1);
						mMatrixY += (16.0f - mMatrixY) / (safeSpeed * 16.0f);
						mMatrixZ += (152.0f - mMatrixZ) / (safeSpeed * 16.0f);
						mRotationZ += (0.0f - mRotationZ) / (safeSpeed * 22.0f);
					}
					if (mPackageY < -360.0f)
						return true;
					break;
				}
			}

			if (mPhase == Phase::ENTER_INTRO || mPhase == Phase::INTRO || mPhase == Phase::ENTER_PACKAGE)
			{
				if (mIntroOverlayAlpha < 0.0f && mSkipButtonAlpha < 256.0f)
					mSkipButtonAlpha = std::min(256.0f, mSkipButtonAlpha + 480.0f * dt);
			}
			if (mPhase == Phase::TITLE)
			{
				mPromptBlinkTime += dt;
				if (mPromptBlinkTime >= 1.0f)
					mPromptBlinkTime -= 1.0f;
			}
			else
			{
				mPromptBlinkTime = 0.0f;
			}
			return false;
		}

		bool takeStopMusicRequest()
		{
			const bool requested = mStopMusicRequested;
			mStopMusicRequested = false;
			return requested;
		}

		void render(Drawer& drawer, const Recti& viewport)
		{
			const Vec2i viewportPos = viewport.getPos();
			const Vec2i viewportSize = viewport.getSize();
			if (viewportSize.x <= 0 || viewportSize.y <= 0)
				return;

			const float scaleX = (float)viewportSize.x / 424.0f;
			const float scaleY = (float)viewportSize.y / 240.0f;
			const Rectf fullViewport((float)viewportPos.x, (float)viewportPos.y, (float)viewportSize.x, (float)viewportSize.y);
			drawer.setBlendMode(BlendMode::OPAQUE);
			drawer.drawRect(fullViewport, Color::WHITE);

			switch (mPhase)
			{
				case Phase::ENTER_INTRO:
				case Phase::INTRO:
					drawModel(drawer, mIntroMesh, mIntroTexture, viewportPos, scaleX, scaleY, mIntroFrame, identityMatrix(), false);
					drawSkipButton(drawer, viewportPos, scaleX, scaleY, mSkipButtonAlpha / 256.0f);
					if (mPhase == Phase::ENTER_INTRO && mIntroOverlayAlpha > 0.0f)
					{
						drawer.setBlendMode(BlendMode::ALPHA);
						drawer.drawRect(fullViewport, Color(0.0f, 0.0f, 0.0f, std::min(1.0f, mIntroOverlayAlpha / 255.0f)));
					}
					break;

				case Phase::ENTER_PACKAGE:
					drawPackageBackdrop(drawer, viewportPos, viewportSize, scaleY);
					drawModel(drawer, mIntroMesh, mIntroTexture, viewportPos, scaleX, scaleY, mIntroFrame, identityMatrix(), false);
					drawModel(drawer, mPackageMesh, mPackageTexture, viewportPos, scaleX, scaleY, mBoxFrame,
						buildTransform(mPackageScale, 0.0f, mRotationY, 0.0f, 0.0f, 0.0f, 200.0f), true);
					drawSkipButton(drawer, viewportPos, scaleX, scaleY, mSkipButtonAlpha / 256.0f);
					break;

				case Phase::TITLE:
					drawPackageBackdrop(drawer, viewportPos, viewportSize, scaleY);
					drawModel(drawer, mPackageMesh, mPackageTexture, viewportPos, scaleX, scaleY, mBoxFrame,
						buildTransform(mPackageScale, 0.0f, mRotationY, 0.0f, mPackageX, 0.0f, 200.0f), true);
					drawTitleLogo(drawer, viewportPos, scaleX, scaleY);
					if (mFadeRectAlpha > 0.0f)
					{
						drawer.setBlendMode(BlendMode::ALPHA);
						drawer.drawRect(fullViewport, Color(1.0f, 1.0f, 1.0f, mFadeRectAlpha / 256.0f));
					}
					break;

				case Phase::EXIT_TITLE:
					drawPackageBackdrop(drawer, viewportPos, viewportSize, scaleY);
					drawModel(drawer, mPackageMesh, mPackageTexture, viewportPos, scaleX, scaleY, mBoxFrame,
						buildTransform(1.0f, 0.0f, mRotationY, 0.0f, mPackageX, 0.0f, 200.0f), true);
					drawTitleLogo(drawer, viewportPos, scaleX, scaleY);
					if (mIntroOverlayAlpha > 0.0f)
					{
						drawer.setBlendMode(BlendMode::ALPHA);
						drawer.drawRect(fullViewport, Color(1.0f, 1.0f, 1.0f, std::min(1.0f, mIntroOverlayAlpha)));
					}
					break;

				case Phase::EXIT:
					drawExitBackdrop(drawer, viewportPos, viewportSize, scaleY);
					drawModel(drawer, mPackageMesh, mPackageTexture, viewportPos, scaleX, scaleY, mBoxFrame,
						buildTransform(1.0f, mRotationY, 0.0f, 0.0f, mPackageX, mPackageY, 200.0f), true);
					drawModel(drawer, mCartridgeMesh, mPackageTexture, viewportPos, scaleX, scaleY, 0.0f,
						buildTransform(1.0f, 0.0f, 0.0f, mRotationZ, 0.0f, mMatrixY, mMatrixZ), true);
					break;
			}
		}

	private:
		enum class Phase { ENTER_INTRO, INTRO, ENTER_PACKAGE, TITLE, EXIT_TITLE, EXIT };

		struct Matrix4
		{
			float m[4][4] = {};
		};

		static Matrix4 identityMatrix()
		{
			Matrix4 result;
			for (int i = 0; i < 4; ++i)
				result.m[i][i] = 1.0f;
			return result;
		}

		static Matrix4 multiply(const Matrix4& a, const Matrix4& b)
		{
			Matrix4 result;
			for (int y = 0; y < 4; ++y)
				for (int x = 0; x < 4; ++x)
					for (int k = 0; k < 4; ++k)
						result.m[y][x] += a.m[y][k] * b.m[k][x];
			return result;
		}

		static Matrix4 buildTransform(float scale, float rotationX, float rotationY, float rotationZ,
			float translateX, float translateY, float translateZ)
		{
			const float sx = std::sin(rotationX), cx = std::cos(rotationX);
			const float sy = std::sin(rotationY), cy = std::cos(rotationY);
			const float sz = std::sin(rotationZ), cz = std::cos(rotationZ);
			Matrix4 scaleMatrix = identityMatrix();
			scaleMatrix.m[0][0] = scale;
			scaleMatrix.m[1][1] = scale;
			scaleMatrix.m[2][2] = scale;

			Matrix4 rotateMatrix = identityMatrix();
			rotateMatrix.m[0][0] = (cz * cy) + (sz * (sy * sx));
			rotateMatrix.m[0][1] = (sz * cy) - (cz * (sy * sx));
			rotateMatrix.m[0][2] = sy * cx;
			rotateMatrix.m[1][0] = sz * -cx;
			rotateMatrix.m[1][1] = cz * cx;
			rotateMatrix.m[1][2] = sx;
			rotateMatrix.m[2][0] = (sz * (cy * sx)) - (cz * sy);
			rotateMatrix.m[2][1] = (sz * -sy) - (cz * (cy * sx));
			rotateMatrix.m[2][2] = cy * cx;

			Matrix4 translateMatrix = identityMatrix();
			translateMatrix.m[3][0] = translateX;
			translateMatrix.m[3][1] = translateY;
			translateMatrix.m[3][2] = translateZ;
			return multiply(multiply(scaleMatrix, rotateMatrix), translateMatrix);
		}

		bool tryPackage(const std::wstring& texturePath, const std::wstring& meshPath, const std::wstring& cartridgePath)
		{
			mPackageTexture.clearBitmap();
			mPackageMesh = RSDKv4Model();
			mCartridgeMesh = RSDKv4Model();
			if (!FileHelper::loadTexture(mPackageTexture, texturePath, false))
				return false;
			if (!mPackageMesh.load(meshPath) || !mCartridgeMesh.load(cartridgePath))
			{
				mPackageTexture.clearBitmap();
				mPackageMesh = RSDKv4Model();
				mCartridgeMesh = RSDKv4Model();
				return false;
			}
			return true;
		}

		void advanceIntro(float dt)
		{
			mIntroFrame = std::min(mIntroFrame + dt * 6.0f, (float)(mIntroMesh.mFrameCount - 1));
		}

		void jumpToTitle()
		{
			mPhase = Phase::TITLE;
			mPackageScale = 1.0f;
			mPackageX = -96.0f;
			mPackageY = 0.0f;
			mLogoAlpha = 256.0f;
			mSkipButtonAlpha = 0.0f;
			mFadeRectAlpha = 256.0f;
			mRectY = -48.0f;
			mIntroFrame = (float)std::max<int>(0, (int)mIntroMesh.mFrameCount - 1);
			mSelectionDisabled = true;
			mPromptBlinkTime = 0.0f;
		}

		void drawPackageBackdrop(Drawer& drawer, const Vec2i& viewportPos, const Vec2i& viewportSize, float scaleY)
		{
			const float blueHeight = std::min((float)viewportSize.y, std::max(0.0f, (136.0f - mRectY) * scaleY));
			const float blackBarY = (120.0f - mRectY) * scaleY;
			if (blueHeight > 0.0f)
				drawer.drawRect(Rectf((float)viewportPos.x, (float)viewportPos.y, (float)viewportSize.x, blueHeight),
					Color(160.0f / 255.0f, 192.0f / 255.0f, 1.0f, 1.0f));
			if (blackBarY >= 0.0f && blackBarY < (float)viewportSize.y)
				drawer.drawRect(Rectf((float)viewportPos.x, (float)viewportPos.y + blackBarY, (float)viewportSize.x, 16.0f * scaleY), Color::BLACK);
		}

		void drawExitBackdrop(Drawer& drawer, const Vec2i& viewportPos, const Vec2i& viewportSize, float scaleY)
		{
			const float blueHeight = std::min((float)viewportSize.y, std::max(0.0f, (120.0f - mRectY) * scaleY));
			const float blackBarY = (120.0f - mRectY) * scaleY;
			if (blueHeight > 0.0f)
				drawer.drawRect(Rectf((float)viewportPos.x, (float)viewportPos.y, (float)viewportSize.x, blueHeight),
					Color(160.0f / 255.0f, 192.0f / 255.0f, 1.0f, 1.0f));
			if (blackBarY >= 0.0f && blackBarY < (float)viewportSize.y)
				drawer.drawRect(Rectf((float)viewportPos.x, (float)viewportPos.y + blackBarY, (float)viewportSize.x, 16.0f * scaleY), Color::BLACK);
		}

		void drawSkipButton(Drawer& drawer, const Vec2i& viewportPos, float scaleX, float scaleY, float alpha)
		{
			if (alpha <= 0.0f || !mIntroTexture.isValid())
				return;
			const float x = (float)viewportPos.x + (212.0f - 32.0f - 8.0f + 212.0f) * scaleX;
			const float y = (float)viewportPos.y + (120.0f - (104.0f + 8.0f)) * scaleY;
			drawer.setBlendMode(BlendMode::ALPHA);
			drawer.drawRect(Rectf(x, y, 16.0f * scaleX, 16.0f * scaleY), mIntroTexture,
				Recti(704, 544, 64, 64), Color(1.0f, 1.0f, 1.0f, std::min(1.0f, alpha)));
		}

		void drawTitleLogo(Drawer& drawer, const Vec2i& viewportPos, float scaleX, float scaleY)
		{
			if (mLogoAlpha <= 0.0f || !mLogoTexture.isValid())
				return;
			const float alpha = std::min(1.0f, mLogoAlpha / 256.0f);
			const float x = (float)viewportPos.x + (64.0f - 256.0f * 0.3f + 212.0f) * scaleX;
			const float y = (float)viewportPos.y + (120.0f - (32.0f + 128.0f * 0.3f)) * scaleY;
			drawer.setBlendMode(BlendMode::ALPHA);
			drawer.drawRect(Rectf(x, y, 512.0f * 0.3f * scaleX, 256.0f * 0.3f * scaleY),
				mLogoTexture, Recti(0, 0, 512, 256), Color(1.0f, 1.0f, 1.0f, alpha));

			if (mPromptBlinkTime > 0.5f)
				mHeadingFont.drawText(drawer, viewportPos, scaleX, scaleY, "TOUCH TO START", 64.0f, -96.0f, 0.15f, alpha);
		}

		void drawModel(Drawer& drawer, const RSDKv4Model& model, DrawerTexture& texture, const Vec2i& viewportPos,
			float viewportScaleX, float viewportScaleY, float frame, const Matrix4& matrix, bool useNormalLighting)
		{
			if (model.mUVs.empty() || model.mIndices.empty() || !texture.isValid())
				return;

			const size_t vertexCount = model.mUVs.size();
			const int frameA = std::min(std::max((int)frame, 0), (int)model.mFrameCount - 1);
			const int frameB = std::min(frameA + 1, (int)model.mFrameCount - 1);
			const float blend = std::min(std::max(frame - (float)frameA, 0.0f), 1.0f);
			struct Projected { float x, y, z, u, v, nx, ny, nz, cx, cy, cz; };
			std::vector<Projected> projected(vertexCount);

			for (size_t i = 0; i < vertexCount; ++i)
			{
				RSDKv4ModelVertex a = {};
				RSDKv4ModelVertex b = {};
				if (model.mFrameCount > 1)
				{
					a = model.mFrames[(size_t)frameA * vertexCount + i];
					b = model.mFrames[(size_t)frameB * vertexCount + i];
				}
				else
				{
					a = model.mStaticVertices[i];
					b = a;
				}

				const float vx = a.x + (b.x - a.x) * blend;
				const float vy = a.y + (b.y - a.y) * blend;
				const float vz = a.z + (b.z - a.z) * blend;
				const float rx = vx * matrix.m[0][0] + vy * matrix.m[1][0] + vz * matrix.m[2][0] + matrix.m[3][0];
				const float ry = vx * matrix.m[0][1] + vy * matrix.m[1][1] + vz * matrix.m[2][1] + matrix.m[3][1];
				const float rz = vx * matrix.m[0][2] + vy * matrix.m[1][2] + vz * matrix.m[2][2] + matrix.m[3][2];
				float nx = (a.nx + (b.nx - a.nx) * blend) * matrix.m[0][0] +
					(a.ny + (b.ny - a.ny) * blend) * matrix.m[1][0] +
					(a.nz + (b.nz - a.nz) * blend) * matrix.m[2][0];
				float ny = (a.nx + (b.nx - a.nx) * blend) * matrix.m[0][1] +
					(a.ny + (b.ny - a.ny) * blend) * matrix.m[1][1] +
					(a.nz + (b.nz - a.nz) * blend) * matrix.m[2][1];
				float nz = (a.nx + (b.nx - a.nx) * blend) * matrix.m[0][2] +
					(a.ny + (b.ny - a.ny) * blend) * matrix.m[1][2] +
					(a.nz + (b.nz - a.nz) * blend) * matrix.m[2][2];
				const float normalLength = std::sqrt(nx * nx + ny * ny + nz * nz);
				if (normalLength > 0.0001f)
				{
					nx /= normalLength;
					ny /= normalLength;
					nz /= normalLength;
				}
				else
				{
					nx = 0.0f;
					ny = 0.0f;
					nz = 0.0f;
				}
				projected[i] = {
					(float)viewportPos.x + (212.0f + 136.0f * rx / std::max(1.0f, rz)) * viewportScaleX,
					(float)viewportPos.y + (120.0f - 160.0f * ry / std::max(1.0f, rz)) * viewportScaleY,
					rz, model.mUVs[i].u, model.mUVs[i].v, nx, ny, nz, rx, ry, rz
				};
			}

			struct Triangle
			{
				float depth;
				DrawerMeshVertex v[3];
				DrawerMeshVertex_P2_C4 shade[3];
			};
			std::vector<Triangle> triangles;
			triangles.reserve(model.mIndices.size() / 3);
			for (size_t i = 0; i + 2 < model.mIndices.size(); i += 3)
			{
				const Projected& a = projected[model.mIndices[i]];
				const Projected& b = projected[model.mIndices[i + 1]];
				const Projected& c = projected[model.mIndices[i + 2]];
				if (a.z <= 1.0f || b.z <= 1.0f || c.z <= 1.0f)
					continue;
				Triangle tri = {};
				tri.depth = (a.z + b.z + c.z) / 3.0f;
				const Projected* source[3] = { &a, &b, &c };
				for (int k = 0; k < 3; ++k)
				{
					const Projected& vertex = *source[k];
					tri.v[k] = { Vec2f(vertex.x, vertex.y), Vec2f(vertex.u, vertex.v) };

					float shadeAlpha = 0.0f;
					if (useNormalLighting)
					{
						// RSDKv4 positions its point light at the camera origin.
						float lx = -vertex.cx, ly = -vertex.cy, lz = -vertex.cz;
						const float lightLength = std::sqrt(lx * lx + ly * ly + lz * lz);
						if (lightLength > 0.0001f)
						{
							lx /= lightLength;
							ly /= lightLength;
							lz /= lightLength;
						}
						const float diffuse = std::max(0.0f, vertex.nx * lx + vertex.ny * ly + vertex.nz * lz);
						const float brightness = 0.55f + 0.45f * diffuse;
						shadeAlpha = (1.0f - brightness) * 0.65f;
					}
					tri.shade[k] = { Vec2f(vertex.x, vertex.y), Color(0.0f, 0.0f, 0.0f, shadeAlpha) };
				}
				triangles.push_back(tri);
			}

			std::sort(triangles.begin(), triangles.end(), [](const Triangle& a, const Triangle& b) { return a.depth > b.depth; });
			std::vector<DrawerMeshVertex> vertices;
			std::vector<DrawerMeshVertex_P2_C4> shadeVertices;
			vertices.reserve(triangles.size() * 3);
			if (useNormalLighting)
				shadeVertices.reserve(triangles.size() * 3);
			for (const Triangle& tri : triangles)
			{
				vertices.push_back(tri.v[0]);
				vertices.push_back(tri.v[1]);
				vertices.push_back(tri.v[2]);
				if (useNormalLighting)
				{
					shadeVertices.push_back(tri.shade[0]);
					shadeVertices.push_back(tri.shade[1]);
					shadeVertices.push_back(tri.shade[2]);
				}
			}
			if (!vertices.empty())
			{
				drawer.setBlendMode(BlendMode::ALPHA);
				drawer.drawMesh(vertices, texture);
				if (!shadeVertices.empty())
					drawer.drawMesh(shadeVertices);
			}
		}

		RSDKv4BitmapFont mHeadingFont;
		float mPromptBlinkTime = 0.0f;
		DrawerTexture mIntroTexture;
		DrawerTexture mPackageTexture;
		DrawerTexture mLogoTexture;
		RSDKv4Model mIntroMesh;
		RSDKv4Model mPackageMesh;
		RSDKv4Model mCartridgeMesh;
		Phase mPhase = Phase::ENTER_INTRO;
		float mIntroFrame = 0.0f;
		float mBoxFrame = 16.0f;
		float mPackageScale = 0.0f;
		float mPackageX = 0.0f;
		float mPackageY = 0.0f;
		float mLogoAlpha = 0.0f;
		float mSkipButtonAlpha = 0.0f;
		float mFadeRectAlpha = 0.0f;
		float mRectY = 160.0f;
		float mIntroOverlayAlpha = 320.0f;
		float mRotationY = 0.0f;
		float mRotationZ = -1.57079632679f;
		float mMatrixY = 0.0f;
		float mMatrixZ = 200.0f;
		float mYVelocity = 0.0f;
		float mRectYVelocity = 0.0f;
		bool mSelectionDisabled = false;
		bool mStopMusicRequested = false;
		float mTime = 0.0f;
	};
	class RSDKv4MainMenu
	{
	public:
		enum class PendingAction
		{
			NONE,
			START_GAME,
			TIME_ATTACK,
			OPTIONS
		};

		PendingAction takePendingAction()
		{
			const PendingAction action = mPendingAction;
			mPendingAction = PendingAction::NONE;
			return action;
		}

		bool initialize()
		{
			clear();
			mHeadingFont.load(L"RSDKv4/Data/Game/Menu/Heading_EN");
			FileHelper::loadTexture(mSegaIDTexture, L"RSDKv4/Data/Game/Menu/SegaID.png", false);
			if (!FileHelper::loadTexture(mBackgroundTexture, L"RSDKv4/Data/Game/Menu/BG1.png", false) ||
				!FileHelper::loadTexture(mCircleTexture, L"RSDKv4/Data/Game/Menu/Circle.png", false) ||
				!FileHelper::loadTexture(mIntroTexture, L"RSDKv4/Data/Game/Menu/Intro.png", false) ||
				!mBackgroundCircle1.load(L"RSDKv4/Data/Game/Models/BGCircle1.bin") ||
				!mBackgroundCircle2.load(L"RSDKv4/Data/Game/Models/BGCircle2.bin") ||
				!mBackgroundLines.load(L"RSDKv4/Data/Game/Models/BGLines.bin") ||
				!mTimeAttackMesh.load(L"RSDKv4/Data/Game/Models/TimeAttack.bin") ||
				!mOptionsMesh.load(L"RSDKv4/Data/Game/Models/Options.bin"))
			{
				clear();
				return false;
			}

			mMultiplayerMesh = RSDKv4Model();
			mButtonCount = mMultiplayerMesh.load(L"RSDKv4/Data/Game/Models/2PVS.bin") ? 4 : 3;

			if (!tryStartCartridge(L"RSDKv4/Data/Game/Models/Package_US.png", L"RSDKv4/Data/Game/Models/Cartridge.bin") &&
				!tryStartCartridge(L"RSDKv4/Data/Game/Models/Package_EU.png", L"RSDKv4/Data/Game/Models/Cartridge.bin") &&
				!tryStartCartridge(L"RSDKv4/Data/Game/Models/Package_JP.png", L"RSDKv4/Data/Game/Models/JPCartridge.bin"))
			{
				clear();
				return false;
			}

			mTime = 0.0f;
			mFadeTimer = 0.0f;
			mCircle1Rotation = 0.0f;
			mCircle2Rotation = 0.0f;
			mLineFrame = 0.0f;
			mTimeAttackFrame = 0.0f;
			mButtonMovePos = 0.0f;
			mTargetButtonMovePos = 0.0f;
			mConfirmTimer = 0.0f;
			mStartGamePending = false;
			mStartGameTimer = 0.0f;
			mPendingAction = PendingAction::NONE;
			mTouchActive = false;
			mTouchMoved = false;
			for (float& scale : mButtonScales)
				scale = 0.0f;
			mZ1 = -32.0f;
			mZ2 = -64.0f;
			mZLines = -128.0f;
			for (float& angle : mButtonAngles)
				angle = 0.0f;
			return true;
		}

		void clear()
		{
			mBackgroundTexture.clearBitmap();
			mCircleTexture.clearBitmap();
			mIntroTexture.clearBitmap();
			mSegaIDTexture.clearBitmap();
			mPackageTexture.clearBitmap();
			mHeadingFont.clear();
			mBackgroundCircle1 = RSDKv4Model();
			mBackgroundCircle2 = RSDKv4Model();
			mBackgroundLines = RSDKv4Model();
			mMultiplayerMesh = RSDKv4Model();
			mStartCartridgeMesh = RSDKv4Model();
			mButtonCount = 3;
			mTimeAttackMesh = RSDKv4Model();
			mOptionsMesh = RSDKv4Model();
			mTime = 0.0f;
			mFadeTimer = 0.0f;
			mCircle1Rotation = 0.0f;
			mCircle2Rotation = 0.0f;
			mLineFrame = 0.0f;
			mTimeAttackFrame = 0.0f;
			mButtonMovePos = 0.0f;
			mTargetButtonMovePos = 0.0f;
			mConfirmTimer = 0.0f;
			mStartGamePending = false;
			mStartGameTimer = 0.0f;
			mTouchActive = false;
			mTouchMoved = false;
			for (float& scale : mButtonScales)
				scale = 0.0f;
			mZ1 = -32.0f;
			mZ2 = -64.0f;
			mZLines = -128.0f;
			for (float& angle : mButtonAngles)
				angle = 0.0f;
		}

		bool update(float dt, const Recti& viewport, const Vec2i& screenSize)
		{
			dt = std::min(std::max(dt, 0.0f), 0.05f);
			if (dt <= 0.0f)
				return false;

			if (mStartGamePending)
			{
				mStartGameTimer = std::max(0.0f, mStartGameTimer - dt);
				return (mStartGameTimer <= 0.0f);
			}

			mTime += dt;
			mFadeTimer = std::min(1.5f, mFadeTimer + dt);
			mConfirmTimer = std::max(0.0f, mConfirmTimer - dt);
			mCircle1Rotation -= dt;
			if (mCircle1Rotation < -1.57079632679f)
				mCircle1Rotation += 1.57079632679f;
			mCircle2Rotation += dt;
			if (mCircle2Rotation > 1.57079632679f)
				mCircle2Rotation -= 1.57079632679f;

			mLineFrame += dt * 8.0f;
			if (mBackgroundLines.mFrameCount > 0 && mLineFrame >= (float)mBackgroundLines.mFrameCount)
				mLineFrame = std::fmod(mLineFrame, (float)mBackgroundLines.mFrameCount);
			if (mTimeAttackMesh.mFrameCount > 0)
			{
				mTimeAttackFrame += dt * 16.0f;
				if (mTimeAttackFrame >= (float)mTimeAttackMesh.mFrameCount)
					mTimeAttackFrame = std::fmod(mTimeAttackFrame, (float)mTimeAttackMesh.mFrameCount);
			}

			for (int i = 0; i < mButtonCount; ++i)
			{
				mButtonAngles[i] -= dt;
				if (mButtonAngles[i] < -1.57079632679f)
					mButtonAngles[i] += 1.57079632679f;

				if (mButtonScales[i] < 0.2f)
				{
					const float denominator = std::max(0.01f, 60.0f * dt * 16.0f);
					mButtonScales[i] += (0.25f - mButtonScales[i]) / denominator;
					mButtonScales[i] = std::min(0.2f, mButtonScales[i]);
				}
			}

			const auto& input = InputManager::instance();
			const auto& controller = input.getController(0);
			if (controller.Right.justPressedOrRepeat())
				setTargetButton(getSelectedButton() + 1);
			else if (controller.Left.justPressedOrRepeat())
				setTargetButton(getSelectedButton() - 1);

			if (controller.A.justPressed() || controller.Start.justPressed())
				confirmSelectedButton();

			const auto& touches = input.getActiveTouches();
			if (!touches.empty())
			{
				const Vec2f position = touches[0].mPosition;
				if (!mTouchActive)
				{
					mTouchActive = true;
					mTouchStart = position;
					mTouchLast = position;
					mTouchMoved = false;
				}
				else
				{
					const Vec2f delta = position - mTouchLast;
					if (std::abs(position.x - mTouchStart.x) > 0.018f ||
						std::abs(position.y - mTouchStart.y) > 0.045f)
						mTouchMoved = true;
					if (mTouchMoved)
					{
						mButtonMovePos += delta.x * 1.8f;
						clampButtonMove();
						mTargetButtonMovePos = mButtonMovePos;
					}
					mTouchLast = position;
				}
			}
			else if (mTouchActive)
			{
				if (mTouchMoved)
				{
					const int selected = clampInt((int)std::lround(-mButtonMovePos / BUTTON_INCLINE), 0, mButtonCount - 1);
					setTargetButton(selected);
				}
				else
				{
					const int hit = hitTestButton(mTouchStart, viewport, screenSize);
					if (hit >= 0)
					{
						setTargetButton(hit);
						confirmSelectedButton();
					}
				}
				mTouchActive = false;
				mTouchMoved = false;
			}

			const float moveFactor = std::min(1.0f, dt * 12.0f);
			mButtonMovePos += (mTargetButtonMovePos - mButtonMovePos) * moveFactor;
			if (std::abs(mTargetButtonMovePos - mButtonMovePos) < 0.0005f)
				mButtonMovePos = mTargetButtonMovePos;

			const float speed = std::max(0.01f, dt * 60.0f * 16.0f);
			mZ1 += (160.0f - mZ1) / speed;
			mZ2 += (160.0f - mZ2) / (speed * 1.125f);
			mZLines += (160.0f - mZLines) / (speed * 1.25f);
			return false;
		}

		void render(Drawer& drawer, const Recti& viewport)
		{
			const Vec2i vp = viewport.getPos();
			const Vec2i size = viewport.getSize();
			if (size.x <= 0 || size.y <= 0)
				return;

			const float sx = (float)size.x / 424.0f;
			const float sy = (float)size.y / 240.0f;
			const float fade = std::min(1.0f, mFadeTimer / 1.5f);
			const Rectf full((float)vp.x, (float)vp.y, (float)size.x, (float)size.y);

			drawer.setBlendMode(BlendMode::OPAQUE);
			drawer.drawRect(full, Color(248.0f / 255.0f, 248.0f / 255.0f, 248.0f / 255.0f, 1.0f));
			drawRSDKImage(drawer, vp, sx, sy, mBackgroundTexture, -64.0f, 0.0f, 0.45f, 0.45f,
				256.0f, 256.0f, 512.0f, 512.0f, 0.0f, 0.0f, Color(224.0f / 255.0f, 208.0f / 255.0f, 192.0f / 255.0f, fade));

			const Matrix4 circle1 = buildTransform(1.0f, 0.0f, 0.0f, mCircle1Rotation, 120.0f, 94.0f, mZ1);
			const Matrix4 circle2 = buildTransform(1.0f, 0.0f, 0.0f, mCircle2Rotation, 4.0f, 150.0f, mZ2);
			const Matrix4 lines = buildTransform(1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, mZLines);
			drawSolidModel(drawer, mBackgroundCircle1, 0.0f, circle1, vp, sx, sy,
				Color(224.0f / 255.0f, 208.0f / 255.0f, 192.0f / 255.0f, fade));
			drawSolidModel(drawer, mBackgroundCircle2, 0.0f, circle2, vp, sx, sy,
				Color(224.0f / 255.0f, 208.0f / 255.0f, 192.0f / 255.0f, fade));
			drawSolidModel(drawer, mBackgroundLines, mLineFrame, lines, vp, sx, sy,
				Color(224.0f / 255.0f, 0.0f, 0.0f, fade));

			const char* labels[4] = { "START GAME", "TIME ATTACK", "2 PLAYER VS", "HELP & OPTIONS" };
			const int selectedButton = getSelectedButton();
			for (int i = 0; i < mButtonCount; ++i)
			{
				const float angle = mButtonMovePos + (float)i * BUTTON_INCLINE;
				const float x = 1024.0f * std::sin(angle);
				const float y = 128.0f * std::sin(angle) + 16.0f;
				const float z = -512.0f * std::cos(angle) + 672.0f;
				const float perspective = 160.0f / std::max(1.0f, z);
				const float centerX = 212.0f + 136.0f * x / std::max(1.0f, z);
				const float centerY = 120.0f - 160.0f * y / std::max(1.0f, z);
				const Color circleTint = (i == selectedButton) ? Color(1.0f, 0.75f, 0.0f, fade) : Color(1.0f, 1.0f, 0.0f, fade);
				drawRSDKImage(drawer, vp, sx, sy, mCircleTexture, centerX - 212.0f, 120.0f - centerY,
					mButtonScales[i] * perspective, mButtonScales[i] * perspective, 256.0f, 256.0f, 512.0f, 512.0f,
					0.0f, 0.0f, circleTint);

				const float rotation = mButtonAngles[i];
				if (i == 0)
				{
					const Matrix4 matrix = buildTransform(1.0f, std::sin(rotation), rotation, 0.0f, x, y, z - 8.0f);
					drawTexturedModel(drawer, mStartCartridgeMesh, mPackageTexture, 0.0f, matrix, vp, sx, sy, true);
				}
				else if (i == 1)
				{
					const Matrix4 matrix = buildTransform(1.0f, 0.0f, std::sin(rotation) * 0.5f, 0.0f, x, y, z - 8.0f);
					drawTexturedModel(drawer, mTimeAttackMesh, mIntroTexture, mTimeAttackFrame, matrix, vp, sx, sy, true);
				}
				else if (mButtonCount == 4 && i == 2)
				{
					const Matrix4 matrix = buildTransform(1.0f, 0.0f, std::sin(rotation) * 0.5f, 0.0f, x, y, z - 8.0f);
					drawTexturedModel(drawer, mMultiplayerMesh, mIntroTexture, 0.0f, matrix, vp, sx, sy, true);
				}
				else
				{
					const Matrix4 matrix = buildTransform(1.0f, 0.0f, 0.0f, rotation, x, y, z - 8.0f);
					drawTexturedModel(drawer, mOptionsMesh, mIntroTexture, 0.0f, matrix, vp, sx, sy, true);
				}

				if (std::abs(angle) < 0.012f)
				{
					const float textScale = 0.15f * perspective;
					float alpha = fade;
					if (i == selectedButton && mConfirmTimer > 0.0f && (((int)(mConfirmTimer * 16.0f) & 1) == 0))
						alpha *= 0.15f;
					mHeadingFont.drawText(drawer, vp, sx, sy, labels[i],
						136.0f * x / std::max(1.0f, z),
						160.0f * (y - 72.0f) / std::max(1.0f, z),
						textScale, alpha);
				}
			}

			// The original mobile menu places the SEGA ID badge in the lower-right corner.
			if (mSegaIDTexture.isValid())
			{
				drawRSDKImage(drawer, vp, sx, sy, mSegaIDTexture, 180.0f, -92.0f, 0.25f, 0.25f,
					64.0f, 64.0f, 128.0f, 128.0f, 0.0f, 0.0f, Color(1.0f, 1.0f, 1.0f, fade));
			}

			if (mStartGamePending)
			{
				const float transitionAlpha = 1.0f - std::min(1.0f, mStartGameTimer / 0.30f);
				if (transitionAlpha > 0.0f)
				{
					drawer.setBlendMode(BlendMode::ALPHA);
					drawer.drawRect(full, Color(0.0f, 0.0f, 0.0f, transitionAlpha));
				}
			}
		}

	private:
		static const constexpr float BUTTON_INCLINE = 0.15707964f;

		static int clampInt(int value, int minimum, int maximum)
		{
			return std::min(maximum, std::max(minimum, value));
		}

		int getSelectedButton() const
		{
			return clampInt((int)std::lround(-mTargetButtonMovePos / BUTTON_INCLINE), 0, mButtonCount - 1);
		}

		void clampButtonMove()
		{
			const float maximumOffset = -(float)(mButtonCount - 1) * BUTTON_INCLINE;
			mButtonMovePos = std::min(0.0f, std::max(maximumOffset, mButtonMovePos));
		}

		void setTargetButton(int button)
		{
			button = clampInt(button, 0, mButtonCount - 1);
			mTargetButtonMovePos = -(float)button * BUTTON_INCLINE;
		}

		void confirmSelectedButton()
		{
			if (mStartGamePending)
				return;

			const int selected = getSelectedButton();
			PendingAction action = PendingAction::NONE;
			if (selected == 0)
				action = PendingAction::START_GAME;
			else if (selected == 1)
				action = PendingAction::TIME_ATTACK;
			else if (selected == mButtonCount - 1)
				action = PendingAction::OPTIONS;

			mConfirmTimer = 0.55f;
			if (action != PendingAction::NONE)
			{
				mPendingAction = action;
				mStartGamePending = true;
				mStartGameTimer = 0.30f;
			}
		}

		int hitTestButton(const Vec2f& normalizedTouch, const Recti& viewport, const Vec2i& screenSize) const
		{
			if (viewport.width <= 0 || viewport.height <= 0 || screenSize.x <= 0 || screenSize.y <= 0)
				return -1;

			const float screenX = normalizedTouch.x * (float)screenSize.x;
			const float screenY = normalizedTouch.y * (float)screenSize.y;
			const float logicalX = ((screenX - (float)viewport.x) / (float)viewport.width) * 424.0f - 212.0f;
			const float logicalY = 120.0f - ((screenY - (float)viewport.y) / (float)viewport.height) * 240.0f;

			for (int i = 0; i < mButtonCount; ++i)
			{
				const float angle = mButtonMovePos + (float)i * BUTTON_INCLINE;
				const float x = 1024.0f * std::sin(angle);
				const float y = 128.0f * std::sin(angle) + 16.0f;
				const float z = -512.0f * std::cos(angle) + 672.0f;
				const float centerX = 212.0f + 136.0f * x / std::max(1.0f, z);
				const float centerY = 120.0f - 160.0f * y / std::max(1.0f, z);
				const float dx = logicalX - centerX;
				const float dy = logicalY - centerY;
				if (dx * dx + dy * dy <= 48.0f * 48.0f)
					return i;
			}
			return -1;
		}

		struct Matrix4 { float m[4][4] = {}; };

		static Matrix4 identityMatrix()
		{
			Matrix4 r;
			for (int i = 0; i < 4; ++i)
				r.m[i][i] = 1.0f;
			return r;
		}

		static Matrix4 multiply(const Matrix4& a, const Matrix4& b)
		{
			Matrix4 r;
			for (int y = 0; y < 4; ++y)
				for (int x = 0; x < 4; ++x)
					for (int k = 0; k < 4; ++k)
						r.m[y][x] += a.m[y][k] * b.m[k][x];
			return r;
		}

		static Matrix4 buildTransform(float scale, float rotationX, float rotationY, float rotationZ,
			float x, float y, float z)
		{
			const float sx = std::sin(rotationX), cx = std::cos(rotationX);
			const float sy = std::sin(rotationY), cy = std::cos(rotationY);
			const float sz = std::sin(rotationZ), cz = std::cos(rotationZ);
			Matrix4 s = identityMatrix();
			s.m[0][0] = scale; s.m[1][1] = scale; s.m[2][2] = scale;
			Matrix4 r = identityMatrix();
			r.m[0][0] = (cz * cy) + (sz * (sy * sx));
			r.m[0][1] = (sz * cy) - (cz * (sy * sx));
			r.m[0][2] = sy * cx;
			r.m[1][0] = sz * -cx;
			r.m[1][1] = cz * cx;
			r.m[1][2] = sx;
			r.m[2][0] = (sz * (cy * sx)) - (cz * sy);
			r.m[2][1] = (sz * -sy) - (cz * (cy * sx));
			r.m[2][2] = cy * cx;
			Matrix4 t = identityMatrix();
			t.m[3][0] = x; t.m[3][1] = y; t.m[3][2] = z;
			return multiply(multiply(s, r), t);
		}

		static void drawRSDKImage(Drawer& drawer, const Vec2i& vp, float sx, float sy, DrawerTexture& texture,
			float x, float y, float scaleX, float scaleY, float pivotX, float pivotY,
			float width, float height, float srcX, float srcY, const Color& tint)
		{
			if (!texture.isValid() || tint.a <= 0.0f)
				return;
			const float left = 212.0f + x - pivotX * scaleX;
			const float top = 120.0f - y - pivotY * scaleY;
			drawer.setBlendMode(BlendMode::ALPHA);
			drawer.drawRect(Rectf((float)vp.x + left * sx, (float)vp.y + top * sy,
				width * scaleX * sx, height * scaleY * sy),
				texture, Recti((int)srcX, (int)srcY, (int)width, (int)height), tint);
		}

		static void fetchVertex(const RSDKv4Model& model, size_t index, int frameA, int frameB, float blend,
			RSDKv4ModelVertex& out)
		{
			if (model.mFrameCount > 1)
			{
				const size_t baseA = (size_t)frameA * model.mUVs.size() + index;
				const size_t baseB = (size_t)frameB * model.mUVs.size() + index;
				const RSDKv4ModelVertex& a = model.mFrames[baseA];
				const RSDKv4ModelVertex& b = model.mFrames[baseB];
				out.x = a.x + (b.x - a.x) * blend;
				out.y = a.y + (b.y - a.y) * blend;
				out.z = a.z + (b.z - a.z) * blend;
				out.nx = a.nx + (b.nx - a.nx) * blend;
				out.ny = a.ny + (b.ny - a.ny) * blend;
				out.nz = a.nz + (b.nz - a.nz) * blend;
			}
			else
			{
				out = model.mStaticVertices[index];
			}
		}

		static void projectVertex(const RSDKv4ModelVertex& v, const Matrix4& matrix,
			const Vec2i& vp, float sx, float sy, float u, float vv,
			float& x, float& y, float& z, float& nx, float& ny, float& nz, float& cx, float& cy, float& cz)
		{
			const float rx = v.x * matrix.m[0][0] + v.y * matrix.m[1][0] + v.z * matrix.m[2][0] + matrix.m[3][0];
			const float ry = v.x * matrix.m[0][1] + v.y * matrix.m[1][1] + v.z * matrix.m[2][1] + matrix.m[3][1];
			const float rz = v.x * matrix.m[0][2] + v.y * matrix.m[1][2] + v.z * matrix.m[2][2] + matrix.m[3][2];
			x = (float)vp.x + (212.0f + 136.0f * rx / std::max(1.0f, rz)) * sx;
			y = (float)vp.y + (120.0f - 160.0f * ry / std::max(1.0f, rz)) * sy;
			z = rz;
			nx = v.nx * matrix.m[0][0] + v.ny * matrix.m[1][0] + v.nz * matrix.m[2][0];
			ny = v.nx * matrix.m[0][1] + v.ny * matrix.m[1][1] + v.nz * matrix.m[2][1];
			nz = v.nx * matrix.m[0][2] + v.ny * matrix.m[1][2] + v.nz * matrix.m[2][2];
			const float n = std::sqrt(nx * nx + ny * ny + nz * nz);
			if (n > 0.0001f) { nx /= n; ny /= n; nz /= n; }
			cx = rx; cy = ry; cz = rz;
			(void)u; (void)vv;
		}

		void drawSolidModel(Drawer& drawer, const RSDKv4Model& model, float frame, const Matrix4& matrix,
			const Vec2i& vp, float sx, float sy, const Color& color)
		{
			if (model.mUVs.empty() || model.mIndices.empty() || model.mFrameCount == 0 || color.a <= 0.0f)
				return;
			const int fa = std::min(std::max((int)frame, 0), (int)model.mFrameCount - 1);
			const int fb = std::min(fa + 1, (int)model.mFrameCount - 1);
			const float blend = std::min(std::max(frame - (float)fa, 0.0f), 1.0f);
			struct V { float x, y, z; };
			std::vector<V> p(model.mUVs.size());
			for (size_t i = 0; i < p.size(); ++i)
			{
				RSDKv4ModelVertex v;
				fetchVertex(model, i, fa, fb, blend, v);
				float nx, ny, nz, cx, cy, cz;
				projectVertex(v, matrix, vp, sx, sy, 0.0f, 0.0f, p[i].x, p[i].y, p[i].z, nx, ny, nz, cx, cy, cz);
			}
			std::vector<DrawerMeshVertex_P2_C4> vertices;
			vertices.reserve(model.mIndices.size());
			for (size_t i = 0; i + 2 < model.mIndices.size(); i += 3)
			{
				const uint16 ia = model.mIndices[i], ib = model.mIndices[i + 1], ic = model.mIndices[i + 2];
				if (p[ia].z <= 1.0f || p[ib].z <= 1.0f || p[ic].z <= 1.0f)
					continue;
				vertices.push_back({ Vec2f(p[ia].x, p[ia].y), color });
				vertices.push_back({ Vec2f(p[ib].x, p[ib].y), color });
				vertices.push_back({ Vec2f(p[ic].x, p[ic].y), color });
			}
			if (!vertices.empty())
			{
				drawer.setBlendMode(BlendMode::ALPHA);
				drawer.drawMesh(vertices);
			}
		}

		void drawTexturedModel(Drawer& drawer, const RSDKv4Model& model, DrawerTexture& texture, float frame,
			const Matrix4& matrix, const Vec2i& vp, float sx, float sy, bool normals)
		{
			if (model.mUVs.empty() || model.mIndices.empty() || !texture.isValid() || model.mFrameCount == 0)
				return;
			const int fa = std::min(std::max((int)frame, 0), (int)model.mFrameCount - 1);
			const int fb = std::min(fa + 1, (int)model.mFrameCount - 1);
			const float blend = std::min(std::max(frame - (float)fa, 0.0f), 1.0f);
			struct V { float x, y, z, u, v, nx, ny, nz, cx, cy, cz; };
			std::vector<V> p(model.mUVs.size());
			for (size_t i = 0; i < p.size(); ++i)
			{
				RSDKv4ModelVertex vertex;
				fetchVertex(model, i, fa, fb, blend, vertex);
				projectVertex(vertex, matrix, vp, sx, sy, model.mUVs[i].u, model.mUVs[i].v,
					p[i].x, p[i].y, p[i].z, p[i].nx, p[i].ny, p[i].nz, p[i].cx, p[i].cy, p[i].cz);
				p[i].u = model.mUVs[i].u;
				p[i].v = model.mUVs[i].v;
			}
			struct Tri { float depth; DrawerMeshVertex v[3]; DrawerMeshVertex_P2_C4 shade[3]; };
			std::vector<Tri> tris;
			tris.reserve(model.mIndices.size() / 3);
			for (size_t i = 0; i + 2 < model.mIndices.size(); i += 3)
			{
				const V& a = p[model.mIndices[i]], &b = p[model.mIndices[i + 1]], &c = p[model.mIndices[i + 2]];
				if (a.z <= 1.0f || b.z <= 1.0f || c.z <= 1.0f)
					continue;
				Tri tri = {};
				tri.depth = (a.z + b.z + c.z) / 3.0f;
				const V* source[3] = { &a, &b, &c };
				for (int k = 0; k < 3; ++k)
				{
					const V& v = *source[k];
					tri.v[k] = { Vec2f(v.x, v.y), Vec2f(v.u, v.v) };
					float shade = 0.0f;
					if (normals)
					{
						float lx = -v.cx, ly = -v.cy, lz = -v.cz;
						const float ln = std::sqrt(lx * lx + ly * ly + lz * lz);
						if (ln > 0.0001f) { lx /= ln; ly /= ln; lz /= ln; }
						const float diffuse = std::max(0.0f, v.nx * lx + v.ny * ly + v.nz * lz);
						const float brightness = 0.55f + 0.45f * diffuse;
						shade = (1.0f - brightness) * 0.65f;
					}
					tri.shade[k] = { Vec2f(v.x, v.y), Color(0.0f, 0.0f, 0.0f, shade) };
				}
				tris.push_back(tri);
			}
			std::sort(tris.begin(), tris.end(), [](const Tri& a, const Tri& b) { return a.depth > b.depth; });
			std::vector<DrawerMeshVertex> vertices;
			std::vector<DrawerMeshVertex_P2_C4> shade;
			vertices.reserve(tris.size() * 3);
			for (const Tri& tri : tris)
			{
				for (int k = 0; k < 3; ++k)
					vertices.push_back(tri.v[k]);
				if (normals)
					for (int k = 0; k < 3; ++k)
						shade.push_back(tri.shade[k]);
			}
			if (!vertices.empty())
			{
				drawer.setBlendMode(BlendMode::ALPHA);
				drawer.drawMesh(vertices, texture);
				if (!shade.empty())
					drawer.drawMesh(shade);
			}
		}

		bool tryStartCartridge(const std::wstring& texturePath, const std::wstring& meshPath)
		{
			mPackageTexture.clearBitmap();
			mStartCartridgeMesh = RSDKv4Model();
			return FileHelper::loadTexture(mPackageTexture, texturePath, false) &&
				mStartCartridgeMesh.load(meshPath);
		}

		DrawerTexture mBackgroundTexture;
		DrawerTexture mCircleTexture;
		DrawerTexture mIntroTexture;
		DrawerTexture mPackageTexture;
		DrawerTexture mSegaIDTexture;
		RSDKv4BitmapFont mHeadingFont;
		RSDKv4Model mBackgroundCircle1;
		RSDKv4Model mBackgroundCircle2;
		RSDKv4Model mBackgroundLines;
		RSDKv4Model mMultiplayerMesh;
		RSDKv4Model mStartCartridgeMesh;
		RSDKv4Model mTimeAttackMesh;
		RSDKv4Model mOptionsMesh;
		int mButtonCount = 3;
		float mTime = 0.0f;
		float mFadeTimer = 0.0f;
		float mCircle1Rotation = 0.0f;
		float mCircle2Rotation = 0.0f;
		float mLineFrame = 0.0f;
		float mTimeAttackFrame = 0.0f;
		float mButtonMovePos = 0.0f;
		float mTargetButtonMovePos = 0.0f;
		float mConfirmTimer = 0.0f;
		bool mStartGamePending = false;
		float mStartGameTimer = 0.0f;
		PendingAction mPendingAction = PendingAction::NONE;
		Vec2f mTouchStart;
		Vec2f mTouchLast;
		bool mTouchActive = false;
		bool mTouchMoved = false;
		float mButtonScales[4] = {};
		float mZ1 = -32.0f, mZ2 = -64.0f, mZLines = -128.0f;
		float mButtonAngles[4] = {};
	};
	RSDKv4MainMenu& getRSDKv4MainMenu()
	{
		static RSDKv4MainMenu menu;
		return menu;
	}

	RSDKv4TitleIntro& getRSDKv4TitleIntro()
	{
		static RSDKv4TitleIntro intro;
		return intro;
	}
#endif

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
	getRSDKv4TitleIntro().clear();
	getRSDKv4MainMenu().clear();
	mRSDKv4IntroActive = false;
	mRSDKv4MainMenuActive = false;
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

#if defined(PLATFORM_ANDROID)
	if (mRSDKv4IntroActive || mRSDKv4MainMenuActive)
	{
		const float dt = std::min(timeElapsed, 0.05f);
		if (mRSDKv4MainMenuActive)
		{
			RSDKv4MainMenu& mainMenu = getRSDKv4MainMenu();
			if (mainMenu.update(dt, mGameView->getGameViewportRect(), FTX::screenSize()))
			{
				const RSDKv4MainMenu::PendingAction action = mainMenu.takePendingAction();
				mRSDKv4MainMenuActive = false;
				mainMenu.clear();
				AudioOut::instance().stopSoundContext(AudioOut::CONTEXT_MENU + AudioOut::CONTEXT_MUSIC);
				InputManager::instance().setTouchInputMode(InputManager::TouchInputMode::NORMAL_CONTROLS);

				switch (action)
				{
					case RSDKv4MainMenu::PendingAction::START_GAME:
					{
						Game::instance().startIntoDataSelect();
						onStartGame();
						break;
					}

					case RSDKv4MainMenu::PendingAction::TIME_ATTACK:
					{
						mCurrentState = State::MAIN_MENU;
						if (mMenuBackground->getParent() != mGameView)
							mGameView->addChild(*mMenuBackground);
						mMenuBackground->openTimeAttackMenu();
						mGameView->startFadingIn();
						break;
					}

					case RSDKv4MainMenu::PendingAction::OPTIONS:
					{
						mCurrentState = State::MAIN_MENU;
						if (mMenuBackground->getParent() != mGameView)
							mGameView->addChild(*mMenuBackground);
						mMenuBackground->openOptions(false);
						mGameView->startFadingIn();
						break;
					}

					case RSDKv4MainMenu::PendingAction::NONE:
					default:
					{
						if (getRSDKv4MainMenu().initialize())
							mRSDKv4MainMenuActive = true;
						break;
					}
				}
			}
		}
		else if (mRSDKv4IntroActive)
		{
			if (mRSDKv4IntroInputLock > 0.0f)
				mRSDKv4IntroInputLock = std::max(0.0f, mRSDKv4IntroInputLock - dt);

			const bool inputDown = InputManager::instance().anythingPressed();
			const bool pressed = (mRSDKv4IntroInputLock <= 0.0f) && inputDown && !mRSDKv4PrevInputDown;
			mRSDKv4PrevInputDown = inputDown;
			RSDKv4TitleIntro& intro = getRSDKv4TitleIntro();
			const bool finished = intro.update(dt, pressed);
			if (intro.takeStopMusicRequest())
				AudioOut::instance().stopSoundContext(AudioOut::CONTEXT_MENU + AudioOut::CONTEXT_MUSIC);
			if (finished)
			{
				mRSDKv4IntroActive = false;
				intro.clear();
				if (getRSDKv4MainMenu().initialize())
				{
					mRSDKv4MainMenuActive = true;
					InputManager::instance().setTouchInputMode(InputManager::TouchInputMode::HIDDEN_CONTROLS);
					const std::string audioKeyName = "RSDKv4.MainMenu";
					AudioCollection& audioCollection = AudioOut::instance().getAudioCollection();
					if (audioCollection.registerExternalMusic(audioKeyName, L"RSDKv4/Data/Music/MainMenu.ogg",
						AudioCollection::Package::ORIGINAL, true, 106596))
					{
						const uint64 audioKey = rmx::getMurmur2_64(audioKeyName);
						AudioOut::instance().stopSoundContext(AudioOut::CONTEXT_MENU + AudioOut::CONTEXT_MUSIC);
						AudioOut::instance().playAudioDirect(audioKey, AudioOut::SoundRegType::MUSIC, AudioOut::CONTEXT_MENU);
					}
				}
				else
				{
					mRSDKv4MainMenuActive = false;
					Game::instance().startIntoTitleScreen();
				}
			}
		}
	}
#endif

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
	if (mRSDKv4IntroActive && nullptr != mGameView)
	{
		getRSDKv4TitleIntro().render(drawer, mGameView->getGameViewportRect());
		drawer.performRendering();
	}
	if (mRSDKv4MainMenuActive && nullptr != mGameView)
	{
		getRSDKv4MainMenu().render(drawer, mGameView->getGameViewportRect());
		drawer.performRendering();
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
			// Prefer the imported RSDKv4 3D opening when its retail assets are present.
			mCurrentState = State::TITLE_SCREEN;
#if defined(PLATFORM_ANDROID)
			mRSDKv4IntroActive = false;
			mRSDKv4MainMenuActive = false;
			getRSDKv4MainMenu().clear();
			if (isRSDKv4DataPackMounted() && getRSDKv4TitleIntro().initialize())
			{
				const std::string audioKeyName = "RSDKv4.MenuIntro";
				AudioCollection& audioCollection = AudioOut::instance().getAudioCollection();
				if (audioCollection.registerExternalMusic(audioKeyName, L"RSDKv4/Data/Music/MenuIntro.ogg",
					AudioCollection::Package::ORIGINAL, false))
				{
					const uint64 audioKey = rmx::getMurmur2_64(audioKeyName);
					AudioOut::instance().stopSoundContext(AudioOut::CONTEXT_MENU + AudioOut::CONTEXT_MUSIC);
					AudioOut::instance().playAudioDirect(audioKey, AudioOut::SoundRegType::MUSIC, AudioOut::CONTEXT_MENU);
				}
				mRSDKv4IntroActive = true;
				mRSDKv4IntroInputLock = 0.35f;
				mRSDKv4PrevInputDown = InputManager::instance().anythingPressed();
				InputManager::instance().setTouchInputMode(InputManager::TouchInputMode::FULLSCREEN_START);
				break;
			}
#endif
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
