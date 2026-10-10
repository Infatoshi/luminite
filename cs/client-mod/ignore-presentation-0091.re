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
