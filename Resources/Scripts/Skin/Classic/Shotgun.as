// Arma de um perfil com os nomes antigos do OpenSpades (Sight1, Sight2, Pump) e sem script próprio.
// Só desenha as peças que o perfil tem; posições do OpenSpades 0.1.1.
namespace spades {
	class ClassicViewShotgunSkin : BasicViewWeapon {
		private AudioDevice@ audioDevice;
		private Model@ gunModel;
		private Model@ sightModel1;
		private Model@ sightModel2;
		private Model@ pumpModel;

		private AudioChunk@ fireSound;
		private AudioChunk@ fireFarSound;
		private AudioChunk@ fireStereoSound;
		private AudioChunk@ reloadSound;
		private AudioChunk@ cockSound;

		private float gunScale;
		private float globalScale;
		private bool hipAim;

		ClassicViewShotgunSkin(Renderer@ r, AudioDevice@ dev) {
			super(r);
			@audioDevice = dev;
			gunScale = BSpadesClassicGunScale();
			globalScale = 0.033F * BSpadesClassicScale();

			@gunModel = renderer.RegisterModel("Models/Weapons/Shotgun/WeaponNoPump.kv6");
			@sightModel1 = renderer.RegisterModel("Models/Weapons/Shotgun/Sight1.kv6");
			@sightModel2 = renderer.RegisterModel("Models/Weapons/Shotgun/Sight2.kv6");
			@pumpModel = renderer.RegisterModel("Models/Weapons/Shotgun/Pump.kv6");

			@fireSound = dev.RegisterSound("Sounds/Weapons/Shotgun/FireLocal.opus");
			@fireFarSound = dev.RegisterSound("Sounds/Weapons/Shotgun/FireFar.opus");
			@fireStereoSound = dev.RegisterSound("Sounds/Weapons/Shotgun/FireStereo.opus");
			@reloadSound = dev.RegisterSound("Sounds/Weapons/Shotgun/ReloadLocal.opus");
			@cockSound = dev.RegisterSound("Sounds/Weapons/Shotgun/CockLocal.opus");

			@scopeImage = renderer.RegisterImage("Gfx/Shotgun.png");

			hipAim = BSpadesClassicHipAim();
			hasIronSight = !hipAim;
			keepTargetWhileAiming = hipAim;
			ironSightPoint = Vector3(0.0F, 8.5F, BSpadesClassicSightHeight()) * globalScale;
		}

		void WeaponFired() {
			BasicViewWeapon::WeaponFired();
			if (!IsMuted) {
				Vector3 origin = Vector3(0.4F, -0.3F, 0.5F);
				AudioParam param;
				param.volume = 8.0F;
				audioDevice.PlayLocal(fireSound, origin, param);
				param.volume = 1.0F;
				audioDevice.PlayLocal(fireFarSound, origin, param);
				audioDevice.PlayLocal(fireStereoSound, origin, param);
			}
		}

		void ReloadingWeapon() {
			if (!IsMuted) {
				AudioParam param;
				param.volume = 0.2F;
				audioDevice.PlayLocal(reloadSound, Vector3(0.4F, -0.3F, 0.5F), param);
			}
		}

		void ReloadedWeapon() {
			if (!IsMuted) {
				AudioParam param;
				param.volume = 0.2F;
				audioDevice.PlayLocal(cockSound, Vector3(0.4F, -0.3F, 0.5F), param);
			}
		}

		void AddToScene() {
			if (!hipAim and cg_pngScope.BoolValue and AimDownSightStateSmooth > 0.99F) {
				LeftHandPosition = Vector3(0.0F, 0.0F, 0.0F);
				RightHandPosition = Vector3(0.0F, 0.0F, 0.0F);
				return;
			}

			Matrix4 mat = AlignToSight(GetViewWeaponMatrix()) * CreateScaleMatrix(globalScale);
			if (hipAim) {
				// continua como na cintura, um pouco mais baixa
				float aim = AimDownSightStateSmooth;
				mat = CreateTranslateMatrix(Vector3(-0.09F * aim, 0.0F, 0.1F * aim)) * mat;
			}
			Vector3 leftHand = mat * Vector3(1.0F, 6.0F, 1.0F);
			Vector3 rightHand = mat * Vector3(0.0F, -8.0F, 2.0F);

			ModelRenderParam param;
			param.depthHack = true;
			Matrix4 weapMatrix = eyeMatrix * mat;

			param.matrix = weapMatrix * CreateScaleMatrix(gunScale) * CreateTranslateMatrix(-0.5F, 0.0F, 0.0F);
			renderer.AddModel(gunModel, param);

			param.matrix = weapMatrix * CreateTranslateMatrix(0.025F, -9.0F, -4.4F) * CreateScaleMatrix(0.05F);
			if (!hipAim or AimDownSightStateSmooth < 0.5F)
				renderer.AddModel(sightModel1, param);

			param.matrix = weapMatrix * CreateTranslateMatrix(0.025F, 8.5F, -4.4F) * CreateScaleMatrix(0.05F);
			if (!hipAim or AimDownSightStateSmooth < 0.5F)
				renderer.AddModel(sightModel2, param);

			// bombeamento depois do tiro e durante a recarga
			float pump = readyState < 1.0F ? sin(Min(readyState * 1.6F, 1.0F) * PiF) : 0.0F;
			leftHand = mat * Vector3(1.0F, 6.0F - pump * 4.0F, 1.0F);
			param.matrix = weapMatrix * CreateTranslateMatrix(0.0F, pump * -3.0F, 0.0F)
				* CreateScaleMatrix(gunScale) * CreateTranslateMatrix(-0.5F, 0.0F, 0.0F);
			renderer.AddModel(pumpModel, param);

			LeftHandPosition = leftHand;
			RightHandPosition = rightHand;
		}
	}

	IWeaponSkin@ CreateViewShotgunSkin(Renderer@ r, AudioDevice@ dev) {
		return ClassicViewShotgunSkin(r, dev);
	}
}
