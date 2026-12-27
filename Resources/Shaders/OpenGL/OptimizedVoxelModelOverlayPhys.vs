/*
 Copyright (c) 2026 ZeroSpades developers.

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

uniform mat4 projectionViewModelMatrix;
uniform mat4 modelMatrix;
uniform vec3 modelOrigin;
uniform vec2 texScale;

// [x, y, z]
attribute vec3 positionAttribute;

// [u, v]
attribute vec2 textureCoordAttribute;

// [x, y, z]
attribute vec3 normalAttribute;

varying vec4 textureCoord;
varying float flatShading;

// The normal in overlay space, where the camera looks along -Y.
varying vec3 overlayNormal;

uniform vec3 sunLightDirection;

void main() {
	vec4 vertexPos = vec4(modelOrigin + positionAttribute, 1.0);

	gl_Position = projectionViewModelMatrix * vertexPos;

	textureCoord = textureCoordAttribute.xyxy * vec4(texScale, vec2(1.0));

	overlayNormal = normalize((modelMatrix * vec4(normalAttribute, 0.0)).xyz);
	flatShading = max(dot(overlayNormal, sunLightDirection), 0.0);
}
