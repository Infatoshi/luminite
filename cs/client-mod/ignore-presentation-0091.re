^wg:Main\.(ActivePlayerFileData\._isTimerActive|ambientCounter|bgAlphaFarBackLayer|bgAlphaFrontLayer|bgScale|bgWidthScaled|buffAlpha|chatRelease|clearMap|curMusic|dayMusic|displayHeight|displayWidth|_drawCycleCounter|drawRelease|drawsCountedForFPS|fpsCount|frameRate|frameRelease|FrameSkipMode|GamepadCursorAlpha|hasFocus|hotbarScale|initMap|invAlpha|invDir|inventoryBack|IsEnginePreloaded|_itemIconCacheTime|mapReady|mapTimeMax|maxQ|mH|miniMapHeight|_minimapTopRightAnchorOffsetTowardsLeft|miniMapWidth|miniMapX|miniMapY|musicFade|musicNoCrossFade|netRelease|newMusic|offScreenRange|recFastScroll|releaseUI|RGBRelease|sceneBackgroundPos|sceneTile2Pos|sceneTilePos|sceneWallPos|sceneWaterPos|screenLastPosition|screenMaximized|SkipAssemblyLoad|sunCircle|targetSet|toggleFullscreen|uCount|ugBackTransition|undergroundBackground|updateMap|updateRate|updatesCountedForFPS|UpdateTimeAccumulator|upTimer|upTimerMax|upTimerMaxDelay|wFrCounter)\b|^wg:Main\.(AssetSourceController|ChromaPainter|IssueReporter|MapFileMetadata|WorldFileMetadata|PendingPlayer|_drawInterfaceGameTime|backgroundWidth|backgroundHeight)\b|^co:Main\.(gore|dust)\[|^co:Main\.npc\[\d+\]\.nameOver$
^wg:Main\.(ugMusic|drawBackGore|ambientWaterfall(X|Y|Strength)|waterfallSoundSlot\.Value|exitScale|gfxRate|snowDust|oldUndergroundBackground|itemFrameCounter\[[0-9]+\])$
^co:Main\.player\[[0-9]+\]\.itemFlame(Count|Pos\[[0-9]+\])$
^wg:(Main\.(ColorOfSurfaceBackgroundsModified|ColorOfSurfaceBackgroundsBase|ambientLavafall(X|Y|Strength)|mouseText)|Dust\.lavaBubbles|Terraria\.GameContent\.Events\.ScreenDarkness\.(frontColor|screenObstruction))$
^wg:Main\.SettingsUnlock_WorldEvil$
^wg:Main\.invasionProgress(DisplayLeft|Icon|Max|NearInvasion|Alpha|Wave)?$
^wg:Terraria\.Collision\.(up|down)$
^co:Main\.projectile\[[0-9]+\]\.gfxOffY$
^co:Main\.player\[[0-9]+\]\.mount\._data\.texture(Width|Height)$
^wg:Main\.tileShine2\[[0-9]+\]$
# ScreenObstruction.Update (DoUpdate, Main.cs 14751) fades it toward 0.95 while
# the local player is headcovered; only ScreenObstruction.Draw reads it.
^wg:Terraria\.GameContent\.Events\.ScreenObstruction\.screenObstruction$
# Set by tile hover (Player.cs 25968, 28407), read and cleared only by
# DrawInterface_19_SignTileBubble (Main.cs 39029-39048).
^wg:Main\.signBubble$
# Info-accessory display state: written by Main.DrawInfoAccs (Main.cs 40064-40380:
# critter guide and third eye counters, speedSlice, fishing power text) and the
# fishing bobber's text (Projectile.cs 15286-15335); no update code reads them.
^co:Main\.player\[\d+\]\.(accCritterGuideCounter|accCritterGuideNumber|accThirdEyeCounter|accThirdEyeNumber|displayedFishingInfo|speedSlice\[\d+\])$
# Player.headRotation: PlayerDrawSet.BoringSetup_2 sets it from velocity for a
# merman (PlayerDrawSet.cs 1384-1393); update code only adds the death
# animation's spin to it (Player.cs 14648) and only draw code reads it.
^co:Main\.player\[\d+\]\.headRotation$
# Player.cursorItemIconReversed: set by tile hover in Player.Update, cleared by
# Main.DoUpdate every frame (Main.cs 14450), read only by
# DrawInterface_40_InteractItemIcon (Main.cs 38521).
^co:Main\.player\[\d+\]\.cursorItemIconReversed$
# Player.ghostFade and ghostDir: advanced by LegacyPlayerRenderer (333-383),
# read only by draw code (PlayerDrawSet.cs 713, DrawProj_DrawNormalProjs
# Main.cs 28898).
^co:Main\.player\[\d+\]\.(ghostFade|ghostDir)$
# Main.TOWMusicUnlocked: set by UpdateAudio (Main.cs 10096), read by the music
# choice and the config (Main.cs 3681, 33606).
^wg:Main\.TOWMusicUnlocked$
# Main.shimmerShine: constants written by Main.shine(ref Vector3) (Main.cs
# 18664-18666), read by the Color overload (18571); the value only says
# whether this process has called the Vector3 overload yet.
^wg:Main\.shimmerShine\.[XYZ]$
# Mannequin and hat rack display players: TEDisplayDoll.Draw / TEHatRack.Draw
# copy the items in and run ResetEffects, UpdateDyes, PlayerFrame and so on
# on _dollPlayer every draw (TEDisplayDoll.cs 211-240); only draw reads it.
^co:TileEntity\.By(ID|Position)\{[^}]*\}\._dollPlayer\.
# Draw-only player and boss-bar state: Player.shadowDodgeCount
# (LegacyPlayerRenderer 441-456), flameRingRot and flameRingScale
# (DrawInfernoRings, Main.cs 55830-55853), head/body/legPosition (Y set by
# PlayerDrawSet.BoringSetup_2 1346-1364 under gravity flip, read by
# PlayerDrawLayers; update code only adds the death animation's velocities,
# Player.cs 14645-14647), Main.destroyerHB
# (DrawInterface_14_EntityHealthBars, Main.cs 39349-39364).
^co:Main\.player\[\d+\]\.(shadowDodgeCount|flameRingRot|flameRingScale|bodyPosition|headPosition|legPosition)$
^wg:Main\.destroyerHB$
# Inventory UI state: CreativeMenu._initialized (the Journey power menu, built
# on first draw), Main.inventoryScale (DrawInventory, Main.cs 34614-35345) and
# Main.stackCounter (DoDraw's right-click stack timer, Main.cs 53417-53439,
# read only there and by the inventory slot UI).
^wg:Main\.(CreativeMenu\._initialized|inventoryScale|stackCounter)$
# Sandstorm.EmitDust's own state (cosmetic stream): Dust.SandStormCount, the
# count of live sandstorm dust (Dust.cs 413, 1551), read only by EmitDust
# (Sandstorm.cs 164), and Sandstorm._effectsUp, the sky/filter toggle of
# HandleEffectAndSky (Sandstorm.cs 111-114).
^wg:(Dust\.SandStormCount|Terraria\.GameContent\.Events\.Sandstorm\._effectsUp)$
