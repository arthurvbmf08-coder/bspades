#pragma once

namespace spades {
	namespace client {
		/** Uma mancha na superfície da água, em coordenadas do mapa. */
		struct WaterStain {
			float x, y;
			float radius;   // blocos
			float strength; // 0..1
		};
	} // namespace client
} // namespace spades
