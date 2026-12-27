/*
 This file is part of OpenSpades.
 OpenSpades is free software: you can redistribute it and/or modify it under the terms of
 the GNU General Public License as published by the Free Software Foundation, either
 version 3 of the License, or (at your option) any later version.
 */
#pragma once

#include <string>
#include <vector>

#include <Core/Math.h>

#include "IModel.h"

namespace spades {
	namespace client {
		class IRenderer;
		struct ModelRenderParam;

		/** A bullet mark, painted onto the voxels of a body part model. */
		struct Wound {
			enum Part { Head, Torso, ArmRight, ArmLeft, LegRight, LegLeft };
			Part part;
			Vector3 hitPos; // world space, only used until the mark is placed
			Vector3 dir;    // direction of the shot, world space
			bool placed;
			Vector3 frac;   // position of the marked voxel in the model's bounds, 0..1
		};

		namespace gore {
			void Init(IRenderer&);
			void Shutdown();

			/**
			 * Draws the body part model loaded from `path`, with the marks of the parts in
			 * `partMask` (bits of `Wound::Part`) painted on it. `wounds` may be null.
			 */
			void RenderWounded(IRenderer&, IModel&, const ModelRenderParam&, const std::string& path,
			                   std::vector<Wound>* wounds, int partMask);

			/** Torn flesh and a broken bone sticking out towards `dir`. */
			void DrawStump(IRenderer&, const Vector3& pos, const Vector3& dir);

			/** A copy of the weapon model at `path` stained with blood. May return null. */
			Handle<IModel> GetBloodyModel(IRenderer&, const std::string& path);
		} // namespace gore
	} // namespace client
} // namespace spades
