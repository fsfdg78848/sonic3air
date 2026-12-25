/*
*	Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
*	Copyright (C) 2017-2026 by Eukaryot
*
*	Published under the GNU GPLv3 open source software license, see license.txt
*	or https://www.gnu.org/licenses/gpl-3.0.en.html
*/

#pragma once

#include "oxygen/rendering/parts/SpriteManager.h"
#include "oxygen/drawing/DrawCommand.h"
#include "oxygen/drawing/DrawerTexture.h"


class Geometry
{
public:
	enum class Type
	{
		UNDEFINED = 0,
		PLANE,
		SPRITE,
		RECT,
		TEXTURED_RECT,
		TEXTURED_MESH,
		VERTEX_COLOR_MESH,
		EFFECT_BLUR,
		VIEWPORT
	};

public:
	inline virtual ~Geometry() {}

	inline Type getType() const  { return mType; }

	template<typename T> T& as()			  { return static_cast<T&>(*this); }
	template<typename T> const T& as() const  { return static_cast<const T&>(*this); }

public:
	uint16 mRenderQueue = 0;

protected:
	inline Geometry(Type type) : mType(type) {}

private:
	Type mType;
};



class PlaneGeometry : public Geometry
{
public:
	PlaneGeometry(const Recti& activeRect, int planeIndex, bool priorityFlag, uint8 scrollOffsets, uint16 renderQueue);

public:
	int mPlaneIndex = 0;			// Plane index: 0 = plane B, 1 = plane A, 2 = plane W
	bool mPriorityFlag = false;
	Recti mActiveRect;
	uint8 mScrollOffsets = 0;
};


class SpriteGeometry : public Geometry
{
public:
	SpriteGeometry(const renderitems::SpriteInfo& spriteInfo);

public:
	const renderitems::SpriteInfo& mSpriteInfo;
};


class RectGeometry : public Geometry
{
public:
	inline RectGeometry(const Recti& rect, const Color& color) : Geometry(Type::RECT), mRect(rect), mColor(color) {}

public:
	Recti mRect;
	Color mColor;
};


class TexturedRectGeometry : public Geometry
{
public:
	inline TexturedRectGeometry(const Recti& rect, DrawerTexture& drawerTexture, const Color& tintColor, const Color& addedColor) : Geometry(Type::TEXTURED_RECT), mRect(rect), mDrawerTexture(drawerTexture), mTintColor(tintColor), mAddedColor(addedColor) {}

public:
	Recti mRect;
	DrawerTexture& mDrawerTexture;
	Color mTintColor;
	Color mAddedColor;
};


class TexturedMeshGeometry : public Geometry
{
public:
	TexturedMeshGeometry(DrawerTexture& texture, const std::vector<DrawerMeshVertex>& triangles) :
		Geometry(Type::TEXTURED_MESH), mTexture(texture), mTriangles(triangles) {}

public:
	DrawerTexture& mTexture;
	std::vector<DrawerMeshVertex> mTriangles;
};


class VertexColorMeshGeometry : public Geometry
{
public:
	VertexColorMeshGeometry(const std::vector<DrawerMeshVertex_P2_C4>& triangles) :
		Geometry(Type::VERTEX_COLOR_MESH), mTriangles(triangles) {}

public:
	std::vector<DrawerMeshVertex_P2_C4> mTriangles;
};


class EffectBlurGeometry : public Geometry
{
public:
	inline EffectBlurGeometry(int blurValue) : Geometry(Type::EFFECT_BLUR), mBlurValue(blurValue) {}

public:
	int mBlurValue;
};


class ViewportGeometry : public Geometry
{
public:
	inline ViewportGeometry(const Recti& rect) : Geometry(Type::VIEWPORT), mRect(rect) {}

public:
	Recti mRect;
};


class GeometryFactory
{
public:
	PlaneGeometry& createPlaneGeometry(const Recti& activeRect, int planeIndex, bool priorityFlag, uint8 scrollOffsets, uint16 renderQueue)
	{
		return mPlaneGeometryBuffer.createObject(activeRect, planeIndex, priorityFlag, scrollOffsets, renderQueue);
	}

	SpriteGeometry& createSpriteGeometry(const renderitems::SpriteInfo& spriteInfo)
	{
		return mSpriteGeometryBuffer.createObject(spriteInfo);
	}

	RectGeometry& createRectGeometry(const Recti& rect, const Color& color)
	{
		return mRectGeometryBuffer.createObject(rect, color);
	}

	TexturedRectGeometry& createTexturedRectGeometry(const Recti& rect, DrawerTexture& drawerTexture, const Color& tintColor, const Color& addedColor)
	{
		return mTexturedRectGeometryBuffer.createObject(rect, drawerTexture, tintColor, addedColor);
	}

	TexturedMeshGeometry& createTexturedMeshGeometry(DrawerTexture& texture, const std::vector<DrawerMeshVertex>& triangles)
	{
		return mTexturedMeshGeometryBuffer.createObject(texture, triangles);
	}

	VertexColorMeshGeometry& createVertexColorMeshGeometry(const std::vector<DrawerMeshVertex_P2_C4>& triangles)
	{
		return mVertexColorMeshGeometryBuffer.createObject(triangles);
	}

	EffectBlurGeometry& createEffectBlurGeometry(int blurValue)
	{
		return mEffectBlurGeometryBuffer.createObject(blurValue);
	}

	ViewportGeometry& createViewportGeometry(const Recti& rect)
	{
		return mViewportGeometryBuffer.createObject(rect);
	}

	void destroy(Geometry& geometry)
	{
		switch (geometry.getType())
		{
			case Geometry::Type::UNDEFINED:		break;	// This should never happen anyways
			case Geometry::Type::PLANE:			mPlaneGeometryBuffer.destroyObject(static_cast<PlaneGeometry&>(geometry));				 break;
			case Geometry::Type::SPRITE:		mSpriteGeometryBuffer.destroyObject(static_cast<SpriteGeometry&>(geometry));			 break;
			case Geometry::Type::RECT:			mRectGeometryBuffer.destroyObject(static_cast<RectGeometry&>(geometry));				 break;
			case Geometry::Type::TEXTURED_RECT:	mTexturedRectGeometryBuffer.destroyObject(static_cast<TexturedRectGeometry&>(geometry)); break;
			case Geometry::Type::TEXTURED_MESH:	mTexturedMeshGeometryBuffer.destroyObject(static_cast<TexturedMeshGeometry&>(geometry)); break;
			case Geometry::Type::VERTEX_COLOR_MESH: mVertexColorMeshGeometryBuffer.destroyObject(static_cast<VertexColorMeshGeometry&>(geometry)); break;
			case Geometry::Type::EFFECT_BLUR:	mEffectBlurGeometryBuffer.destroyObject(static_cast<EffectBlurGeometry&>(geometry));	 break;
			case Geometry::Type::VIEWPORT:		mViewportGeometryBuffer.destroyObject(static_cast<ViewportGeometry&>(geometry));		 break;
		}
	}

private:
	ObjectPool<PlaneGeometry, 16>		 mPlaneGeometryBuffer;
	ObjectPool<SpriteGeometry, 64>		 mSpriteGeometryBuffer;
	ObjectPool<RectGeometry, 64>		 mRectGeometryBuffer;
	ObjectPool<TexturedRectGeometry, 64> mTexturedRectGeometryBuffer;
	ObjectPool<TexturedMeshGeometry, 16> mTexturedMeshGeometryBuffer;
	ObjectPool<VertexColorMeshGeometry, 16> mVertexColorMeshGeometryBuffer;
	ObjectPool<EffectBlurGeometry, 4>	 mEffectBlurGeometryBuffer;
	ObjectPool<ViewportGeometry, 4>		 mViewportGeometryBuffer;
};
