/*
*	Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
*	Copyright (C) 2017-2026 by Eukaryot
*
*	Published under the GNU GPLv3 open source software license, see license.txt
*	or https://www.gnu.org/licenses/gpl-3.0.en.html
*/

#pragma once

#include <memory>
#include <unordered_map>

#include "oxygen/drawing/DrawerTexture.h"
#include "oxygen/rendering/Geometry.h"

class Renderer;
class OpenGLRenderer;
class SoftwareRenderer;
class RenderParts;
class RenderResources;


class VideoOut : public SingleInstance<VideoOut>
{
public:
	VideoOut();
	~VideoOut();

	void startup();
	void shutdown();
	void reset();

	void handleActiveModsChanged();

	void createRenderer(bool reset);
	void destroyRenderer();
	void setActiveRenderer(bool useOpenGLRenderer, bool reset);

	inline uint32 getScreenWidth() const	{ return mGameResolution.x; }
	inline uint32 getScreenHeight() const	{ return mGameResolution.y; }
	inline Vec2i getScreenSize() const		{ return Vec2i(mGameResolution.x, mGameResolution.y); }
	inline Recti getScreenRect() const		{ return Recti(0, 0, mGameResolution.x, mGameResolution.y); }

	void setScreenSize(uint32 width, uint32 height);
	inline void setScreenSize(Vec2i size)	{ setScreenSize(size.x, size.y); }

	Vec2i getInterpolatedWorldSpaceOffset() const;

	void preFrameUpdate();
	void postFrameUpdate();
	void initAfterSaveStateLoad();

	inline bool useFrameInterpolation() const  { return mFrameInterpolation.mUseInterpolationThisUpdate; }
	void setInterFramePosition(float position);

	bool updateGameScreen();
	void blurGameScreen();

	void preRefreshDebugging();
	void postRefreshDebugging();

	void renderDebugDraw(int debugDrawMode, const Recti& rect);
	void dumpDebugDraw(int debugDrawMode);

	void toggleLayerRendering(int index);
	std::string getLayerRenderingDebugString() const;

	inline RenderParts& getRenderParts()		  { return *mRenderParts; }
	inline RenderResources& getRenderResources()  { return mRenderResources; }
	inline const std::vector<Geometry*>& getGeometries() const  { return mGeometries; }

	inline DrawerTexture& getGameScreenTexture()  { return mGameScreenTexture; }
	void getScreenshot(Bitmap& outBitmap);

	// Script-submitted 2D mesh triangles, collected into the current game frame.
	void queueTexturedTriangle(uint64 spriteKey, const DrawerMeshVertex vertices[3], uint16 renderQueue);
	void queueColorTriangle(const DrawerMeshVertex_P2_C4 vertices[3], uint16 renderQueue);

private:
	void clearGeometries();
	void collectGeometries(std::vector<Geometry*>& geometries);

	void renderGameScreen();

private:
	enum class FrameState
	{
		OUTSIDE_FRAME,		// Not inside a frame simulation, and last frame was rendered (or there was no frame yet)
		INSIDE_FRAME,		// Currently inside a frame simulation
		FRAME_READY			// Last frame was completed, waiting to be rendered
	};

	struct QueuedTexturedMesh
	{
		uint64 mSpriteKey = 0;
		uint16 mRenderQueue = 0;
		std::vector<DrawerMeshVertex> mVertices;
	};

	struct QueuedColorMesh
	{
		uint16 mRenderQueue = 0;
		std::vector<DrawerMeshVertex_P2_C4> mVertices;
	};

	struct MeshTextureCacheEntry
	{
		std::unique_ptr<DrawerTexture> mTexture;
		uint32 mSourceChangeCounter = 0xffffffff;
	};

	DrawerTexture* getComponentSpriteTexture(uint64 spriteKey);

	struct FrameInterpolation
	{
		bool mCurrentlyInterpolating = false;
		bool mUseInterpolationLastUpdate = false;
		bool mUseInterpolationThisUpdate = false;
		float mInterFramePosition = 0.0f;
	};

private:
	Renderer* mActiveRenderer = nullptr;
	SoftwareRenderer* mSoftwareRenderer = nullptr;
#ifdef RMX_WITH_OPENGL_SUPPORT
	OpenGLRenderer* mOpenGLRenderer = nullptr;
#endif

	RenderParts* mRenderParts = nullptr;
	DrawerTexture mGameScreenTexture;
	RenderResources& mRenderResources;

	Vec2i mGameResolution;
	FrameState mFrameState = FrameState::OUTSIDE_FRAME;
	SDL_TicksType mLastFrameTicks = 0;

	FrameInterpolation mFrameInterpolation;
	Vec2i mLastWorldSpaceOffset;

	std::vector<Geometry*> mGeometries;
	GeometryFactory mGeometryFactory;
	uint32 mQueuedMeshTriangleCount = 0;
	std::vector<QueuedTexturedMesh> mQueuedTexturedMeshes;
	std::vector<QueuedColorMesh> mQueuedColorMeshes;
	std::unordered_map<uint64, MeshTextureCacheEntry> mMeshTextureCache;

	bool mDebugDrawRenderingRequested = false;
	bool mPreviouslyHadNewRenderItems = false;
	bool mRequireGameScreenUpdate = false;
};
