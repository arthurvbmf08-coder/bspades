// Arma de um perfil com os nomes antigos do OpenSpades (Sight1, Sight2, Sight3, Magazine) e sem script próprio.
// Só desenha as peças que o perfil tem; posições do OpenSpades 0.1.1.
namespace spades {
	class ClassicViewSMGSkin : BasicViewWeapon {
		private AudioDevice@ audioDevice;
		private Model@ gunModel;
		private Model@ sightModel1;
		private Model@ sightModel2;
		private Model@ sightModel3;
		private Model@ magazineModel;

		private AudioChunk@ fireSound;
		private AudioChunk@ fireFarSound;
		private AudioChunk@ fireStereoSound;
		private AudioChunk@ reloadSound;

		private float gunScale;
		private float globalScale;
		private bool hipAim;

		ClassicViewSMGSkin(Renderer@ r, AudioDevice@ dev) {
			super(r);
			@audioDevice = dev;
			gunScale = BSpadesClassicGunScale();
			globalScale = 0.033F * BSpadesClassicScale();

			@gunModel = renderer.RegisterModel("Models/Weapons/SMG/WeaponNoMagazine.kv6");
			@sightModel1 = renderer.RegisterModel("Models/Weapons/SMG/Sight1.kv6");
			@sightModel2 = renderer.RegisterModel("Models/Weapons/SMG/Sight2.kv6");
			@sightModel3 = renderer.RegisterModel("Models/Weapons/SMG/Sight3.kv6");
			@magazineModel = renderer.RegisterModel("Models/Weapons/SMG/Magazine.kv6");

			@fireSound = dev.RegisterSound("Sounds/Weapons/SMG/FireLocal.opus");
			@fireFarSound = dev.RegisterSound("Sounds/Weapons/SMG/FireFar.opus");
			@fireStereoSound = dev.RegisterSound("Sounds/Weapons/SMG/FireStereo.opus");
			@reloadSound = dev.RegisterSound("Sounds/Weapons/SMG/ReloadLocal.opus");

			@scopeImage = renderer.RegisterImage("Gfx/SMG.png");

			hipAim = BSpadesClassicHipAim();
			hasIronSight = !hipAim;
			keepTargetWhileAiming = hipAim;
			ironSightPoint = Vector3(0.0F, 5.0F, BSpadesClassicSightHeight()) * globalScale;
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

		void Draw2D() {
			// pino fino para as miras em anel: a ponta fica no centro da tela
			if (BSpadesClassicPin() and AimDownSightStateSmooth > 0.95F) {
				float h = renderer.ScreenHeight;
				renderer.ColorP = Vector4(0.02F, 0.02F, 0.02F, 1.0F);
				renderer.DrawImage(renderer.RegisterImage("Gfx/White.tga"),
					AABB2((renderer.ScreenWidth - h * 0.003F) * 0.5F, h * 0.5F, h * 0.003F, h * 0.028F));
			}
			BasicViewWeapon::Draw2D();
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

			param.matrix = weapMatrix * CreateScaleMatrix(gunScale);
			renderer.AddModel(gunModel, param);

			param.matrix = weapMatrix * CreateTranslateMatrix(0.05F, 5.0F, -4.85F) * CreateScaleMatrix(0.1F);
			if (!hipAim or AimDownSightStateSmooth < 0.5F)
				renderer.AddModel(sightModel1, param);

			param.matrix = weapMatrix * CreateTranslateMatrix(0.025F, 5.0F, -4.875F) * CreateScaleMatrix(0.05F);
			if (!hipAim or AimDownSightStateSmooth < 0.5F)
				renderer.AddModel(sightModel2, param);

			param.matrix = weapMatrix * CreateTranslateMatrix(0.04F, -9.0F, -4.9F) * CreateScaleMatrix(0.08F);
			if (AimDownSightStateSmooth < 0.5F)
				renderer.AddModel(sightModel3, param);

			// carregador: sai e volta durante a recarga
			float drop = 0.0F;
			if (IsReloading) {
				float t = ReloadProgress;
				if (t < 0.45F)
					drop = SmoothStep(Min(t / 0.25F, 1.0F));
				else if (t < 0.7F)
					drop = 1.0F - SmoothStep((t - 0.45F) / 0.25F);
				leftHand = Mix(leftHand, mat * Vector3(0.0F, 3.0F, 5.0F + drop * 15.0F), Min(drop * 3.0F, 1.0F));
			}
			param.matrix = weapMatrix * CreateTranslateMatrix(0.0F, 0.0F, drop * 20.0F)
				* CreateScaleMatrix(gunScale);
			renderer.AddModel(magazineModel, param);

			LeftHandPosition = leftHand;
			RightHandPosition = rightHand;
		}
	}

	IWeaponSkin@ CreateViewSMGSkin(Renderer@ r, AudioDevice@ dev) {
		return ClassicViewSMGSkin(r, dev);
	}
}
