# Seus perfis de skin (P1 a P10, separados por time)

```
Profiles/
  TeamA/P1 ... P10
  TeamB/P1 ... P10
```

P1 [TEAM A] e P1 [TEAM B] são o padrão que vem com o client. As pastas `TeamA/P1` e
`TeamB/P1` têm uma cópia desses arquivos: troque um arquivo ali para mudar o padrão
(se apagar, o jogo usa a cópia de dentro do `pak900-TeamSkins.pak`). P2 a P10 são seus.

As armas do P1 usam nomes e posições próprios (ex.: `SightsFront.kv6`, `MagazineFull.kv6`),
diferentes dos espaços P2 a P10 listados abaixo. Os personagens usam os mesmos nomes.

No jogo (Configurações → BSpades configs):

- **THEME**: um número vale para tudo. Tema P3 = time A usa `TeamA/P3` e time B usa `TeamB/P3`.
- **CUSTOM**: cada time tem uma base e, para Rifle, SMG e Shotgun, um perfil de personagem
  e um de arma. Cada time só escolhe entre os próprios perfis.

Copie os arquivos para a pasta do espaço, mantendo os caminhos. Não precisa recompilar:
basta colocar a pasta `Profiles` dentro da pasta `Resources` do jogo e reiniciar.

Arquivo que faltar é substituído: personagem usa o P1 do time, arma e som usam o do jogo
base. Um espaço sem nenhum modelo de uma arma usa a arma P1 do time inteira.

## Personagens

`Models/Player/Rifle/`, `Models/Player/SMG/`, `Models/Player/Shotgun/`:

Head.kv6, Torso.kv6, TorsoCrouch.kv6, Leg.kv6, LegCrouch.kv6, Arms.kv6, Arm.kv6,
UpperArm.kv6, Dead.kv6

Opcionais, para o lado direito: ArmRight.kv6, UpperArmRight.kv6, LegRight.kv6, LegRightCrouch.kv6.

## Armas e sons

Os sons podem ser `.opus` (nomes abaixo) ou `.wav` com o mesmo nome.
`Weapon.kv6` é a arma vista nos outros jogadores e a dropada. Na primeira pessoa são usados
`WeaponNoMagazine.kv6` + `Magazine.kv6` (rifle e SMG) ou `WeaponNoPump.kv6` + `Pump.kv6`
(shotgun).

### Rifle

```
Models/Weapons/Rifle/WeaponNoMagazine.kv6
Models/Weapons/Rifle/Magazine.kv6
Models/Weapons/Rifle/SightRear.kv6
Models/Weapons/Rifle/SightFront.kv6
Models/Weapons/Rifle/SightReflex.kv6
Sounds/Weapons/Rifle/FireLocal.opus
Sounds/Weapons/Rifle/FireFar.opus
Sounds/Weapons/Rifle/FireStereo.opus
Sounds/Weapons/Rifle/V2AmbienceSmall.opus
Sounds/Weapons/Rifle/V2AmbienceLarge.opus
Sounds/Weapons/Rifle/ReloadLocal.opus
Gfx/Rifle.png
Models/Weapons/Rifle/Weapon.kv6
Sounds/Weapons/Rifle/Fire1.opus
Sounds/Weapons/Rifle/Fire2.opus
Sounds/Weapons/Rifle/Fire3.opus
Sounds/Weapons/Rifle/Reload.opus
```

### SMG

```
Models/Weapons/SMG/WeaponNoMagazine.kv6
Models/Weapons/SMG/Magazine.kv6
Models/Weapons/SMG/SightRear.kv6
Models/Weapons/SMG/SightFront.kv6
Models/Weapons/SMG/SightFrontPin.kv6
Models/Weapons/SMG/SightReflex.kv6
Sounds/Weapons/SMG/V2Local1.opus
Sounds/Weapons/SMG/V2Local2.opus
Sounds/Weapons/SMG/V2Local3.opus
Sounds/Weapons/SMG/V2Local4.opus
Sounds/Weapons/SMG/FireFar.opus
Sounds/Weapons/SMG/FireStereo.opus
Sounds/Weapons/SMG/V2AmbienceSmall1.opus
Sounds/Weapons/SMG/V2AmbienceSmall2.opus
Sounds/Weapons/SMG/V2AmbienceSmall3.opus
Sounds/Weapons/SMG/V2AmbienceSmall4.opus
Sounds/Weapons/SMG/V2AmbienceLarge1.opus
Sounds/Weapons/SMG/V2AmbienceLarge2.opus
Sounds/Weapons/SMG/V2AmbienceLarge3.opus
Sounds/Weapons/SMG/V2AmbienceLarge4.opus
Sounds/Weapons/SMG/ReloadLocal.opus
Gfx/SMG.png
Models/Weapons/SMG/Weapon.kv6
Sounds/Weapons/SMG/V2Third1.opus
Sounds/Weapons/SMG/V2Third2.opus
Sounds/Weapons/SMG/V2Third3.opus
Sounds/Weapons/SMG/V2Third4.opus
Sounds/Weapons/SMG/Reload.opus
```

### Shotgun

```
Models/Weapons/Shotgun/WeaponNoPump.kv6
Models/Weapons/Shotgun/Pump.kv6
Models/Weapons/Shotgun/SightFront.kv6
Models/Weapons/Shotgun/SightRear.kv6
Models/Weapons/Shotgun/SightReflex.kv6
Sounds/Weapons/Shotgun/FireLocal.opus
Sounds/Weapons/Shotgun/FireFar.opus
Sounds/Weapons/Shotgun/FireStereo.opus
Sounds/Weapons/Shotgun/V2AmbienceSmall.opus
Sounds/Weapons/Shotgun/V2AmbienceLarge.opus
Sounds/Weapons/Shotgun/ReloadLocal.opus
Sounds/Weapons/Shotgun/CockLocal.opus
Gfx/Shotgun.png
Models/Weapons/Shotgun/Weapon.kv6
Sounds/Weapons/Shotgun/Fire.opus
Sounds/Weapons/Shotgun/Reload.opus
Sounds/Weapons/Shotgun/Cock.opus
```

## Nome no menu (opcional)

Crie `TeamA/P2/name.txt` com o nome na primeira linha (até 24 letras, sem acentos).

## Arma torta, grande ou pequena demais?

As armas dos perfis usam as posições da arma padrão. Para ajustar um modelo, crie
`TeamA/P2/adjust.txt` com uma linha por modelo: `caminho escala x y z`

```
Models/Weapons/SMG/Weapon.kv6 0.5 0 0 0
Models/Weapons/SMG/WeaponNoMagazine.kv6 0.5 0 -3 1
```

A escala multiplica o tamanho; x (lado), y (frente) e z (para baixo) movem o modelo, em
voxels da arma padrão. Reinicie o jogo depois de editar.

## Scripts, Gfx e Sounds por perfil

- `Scripts/Skin/<Rifle|SMG|Shotgun|Spade>/View.as` e `ThirdPerson.as` de cada pasta são
  carregados. Dentro deles use os caminhos normais (`Models/Weapons/...`, `Gfx/...`,
  `Sounds/...`): o jogo procura primeiro na pasta do perfil.
- Imagens podem ficar em `Gfx/`, `Gfx/<Arma>/` ou `Gfx/Skins/<Arma>/`.
- Sons `.wav` ou `.opus`.
- Perfil com `Sight1`/`Sight2` e sem script usa `Scripts/Skin/Classic/`.
- A arma em 3ª pessoa e a arma caída são montadas com as peças da 1ª pessoa.
- Partes preto puro (0,0,0) pegam a cor do time, menos em P5 a P8.

