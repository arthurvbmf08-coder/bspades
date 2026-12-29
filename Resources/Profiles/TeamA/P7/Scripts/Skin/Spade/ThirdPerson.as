/*
 Copyright (c) 2013 yvt
 
 This file is part of OpenSpades.
 
 OpenSpades is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.
 
 OpenSpades is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.
 
 You should have received a copy of the GNU General Public License
 along with OpenSpades.  If not, see <http://www.gnu.org/licenses/>.
 
 */
 
 namespace spades {
	class ThirdPersonSpadeSkin: 
	IToolSkin, IThirdPersonToolSkin, ISpadeSkin {
		private float sprintState;
		private float raiseState;
		private Vector3 teamColor;
		private Matrix4 originMatrix;
		private SpadeActionType actionType;
		private float actionProgress;
		
		float SprintState { 
			set { sprintState = value; }
		}
		
		float RaiseState { 
			set { raiseState = value; }
		}
		
		Vector3 TeamColor { 
			set { teamColor = value; } 
		}
		
		bool IsMuted {
			set {
				// nothing to do
			}
		}
		
		Matrix4 OriginMatrix {
			set { originMatrix = value; }
		}
		
		float PitchBias {
			get {
				float pitch = 0.f; 
				if(actionType == spades::SpadeActionType::Bash) {
					float per = 1.f - actionProgress;
					pitch -= per * 0.7f;
				}
				return pitch;
			}
		}
		
		SpadeActionType ActionType {
			set { actionType = value; }
		}
		
		float ActionProgress {
			set { actionProgress = value; }
		}
		
		private Renderer@ renderer;
		private AudioDevice@ audioDevice;
		private Model@ model1;
		private Model@ model2;
		private ConfigItem sable_rgbSpeed("sable_rgbSpeed", "0.2");
		private float Time;
		
		ThirdPersonSpadeSkin(Renderer@ r, AudioDevice@ dev) {
			@renderer = r;
			@audioDevice = dev;
			@model1 = renderer.RegisterModel
				("Models/Weapons/Spade/part1.kv6");
			@model2 = renderer.RegisterModel
				("Models/Weapons/Spade/part4.kv6");
		}
		
		void Update(float dt) {
			Time += dt;
		}
		
		 Matrix4 CreateEulerAnglesMatrix( Vector3 angles ) {
            Matrix4 mat = CreateRotateMatrix( Vector3(1.0, 0.0, 0.0), angles.x );
            mat = CreateRotateMatrix( Vector3(0.0, 1.0, 0.0), angles.y ) * mat;
            mat = CreateRotateMatrix( Vector3(0.0, 0.0, 1.0), angles.z ) * mat;
            
            return mat;
        }
		
		Vector3 HSV2RGB(float h, float s, float v) {
            if (s == 0.0F)
                return Vector3(v, v, v);

            int i = int(h * 6.0F);
            float f = h * 6.0F - i;
            float p = v * (1.0F - s);
            float q = v * (1.0F - s * f);
            float t = v * (1.0F - s * (1.0F - f));

            i = i % 6;
            switch (i) {
                case 0: return Vector3(v, t, p);
                case 1: return Vector3(q, v, p);
                case 2: return Vector3(p, v, t);
                case 3: return Vector3(p, q, v);
                case 4: return Vector3(t, p, v);
                case 5: return Vector3(v, p, q);
            }

            return Vector3(0, 0, 0);
        }

        Vector3 RGB(float speed) {
            speed = 0.002F * speed;
            auto h = (int(Time * 1000) % int(1.0F / speed)) * speed;
            return HSV2RGB(h, 1.0F, 1.0F);
        }

		void AddToScene() {
			Matrix4 mat = CreateScaleMatrix(0.009f);
			
			mat *= CreateEulerAnglesMatrix(Vector3(1.f,1.5f,1.5f));
			mat *= CreateTranslateMatrix(Vector3(120.f, -110.f, -0.1f));
			
			ModelRenderParam param;
			param.matrix = originMatrix * mat;
			param.customColor = RGB(sable_rgbSpeed.FloatValue);
			renderer.AddModel(model1, param);
			renderer.AddModel(model2, param);
		}
	}
	
	ISpadeSkin@ CreateThirdPersonSpadeSkin(Renderer@ r, AudioDevice@ dev) {
		return ThirdPersonSpadeSkin(r, dev);
	}
}
