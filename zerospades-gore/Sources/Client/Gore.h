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

		/** A bullet mark, kept relative to the bounding box of a body part model. */
		struct Wound {
			enum Part { Head, Torso, ArmRight, ArmLeft, LegRight, LegLeft };
			Part part;
			Vector3 hitPos; // world space, only used until the mark is placed
			Vector3 dir;    // direction of the shot, world space
			bool placed;
			Vector3 frac;   // position in the model's bounds, 0..1
			Vector3 normal; // outward, model space
		};

		namespace gore {
			void Init(IRenderer&);
			void Shutdown();

			/** Draws the marks on `part`, whose model is drawn with `matrix`. */
			void DrawWounds(IRenderer&, std::vector<Wound>&, Wound::Part, const Matrix4& matrix,
			                IModel&);

			/** Torn flesh and a broken bone sticking out towards `dir`. */
			void DrawStump(IRenderer&, const Vector3& pos, const Vector3& dir);

			/** A copy of the weapon model at `path` stained with blood. May return null. */
			Handle<IModel> GetBloodyModel(IRenderer&, const std::string& path);
		} // namespace gore
	} // namespace client
} // namespace spades
