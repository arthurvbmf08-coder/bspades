/*
 Copyright (c) 2026 Fran6nd, ZeroSpades developers.

 This file is part of BSpades, a fork of OpenSpades.

 BSpades is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 BSpades is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with BSpades.  If not, see <http://www.gnu.org/licenses/>.

 */

#include "BrushTool.h"
#include "VoxelEditContext.h"
#include "MirrorTool.h"

namespace spades {
	namespace gui {
		BrushTool::BrushTool() { AddMirrorToggles(options); }

		void BrushTool::UpdateOptions(IVoxelEditContext& ed) {
			ContainerTool::UpdateOptions(ed); SyncMirrorToggles(options, ed); }

		void BrushTool::OnOptionToggled(IVoxelEditContext& ed, const std::string& id, bool value) {
			ContainerTool::OnOptionToggled(ed, id, value);
			ApplyMirrorToggle(ed, id, value);
		}
	} // namespace gui
} // namespace spades
