/* WorldGen.KillTile_MakeTileDust. WorldGen.cs 49144-51089: the dust type
 * table (genRand and Main.rand draws included, translated statement by
 * statement from the C#) and the Dust.NewDust call. NewDust culls off
 * screen before its own draws. ModTile/TileLoader hooks are no-ops. */

#include "world_update_priv.h"

#include "terraria/npc/combat.h"
#include "terraria/world/tile_dust.h"

/* TorchID.Dust, TorchID.cs 73-97. */
static const int32_t k_torch_dust[24] = {
    6, 59, 60, 61, 62, 63, 64, 65, 75, 135, 158, 169, 156, 234, 66, 242, 293,
    294, 295, 296, 297, 298, 307, 310
};

#define GR(a, site) tr_rng_next_max(&sim->gen_rand, (a), (site))
#define GR2(a, b, site) tr_rng_next_range(&sim->gen_rand, (a), (b), (site))
#define MR(a, site) tr_rng_next_max(&sim->main_rand, (a), (site))
#define MR2(a, b, site) tr_rng_next_range(&sim->main_rand, (a), (b), (site))
#define TA(x, y) wu_active(w, (x), (y))
#define TT(x, y) ((int32_t)wu_type(w, (x), (y)))
#define TSOLID(t) (sim->world.tile_solid[(t)] != 0)
#define TSTONE(t) (sim->world.tile_stone[(t)] != 0)
#define TMOSS(t) (sim->world.tile_moss[(t)] != 0)
#define TALCH(t) (sim->world.tile_alch[(t)] != 0)
#define MAXX (sim->world.max_tiles_x)

static int32_t make_tile_dust_type(tr_tick_sim_t *sim, int32_t i, int32_t j,
                                   int32_t T, int32_t FX, int32_t FY, int32_t LIQ)
{
    const tr_world_t *w = wu_wc(sim);
    (void)LIQ;
		int num = 0;
		if (T == 216)
			num = -1;

		if (T == 324)
			num = ((FY != 0) ? (281 + FX / 18) : 280);

		if (T == 216)
			num = -1;

		if (T == 335)
			num = -1;

		if (T == 338)
			num = -1;

		if (T == 0)
			num = 0;

		if (T == 192)
			num = 3;

		if (T == 208)
			num = 126;
		else if (T == 408 || T == 409)
			num = 265;
		else if (T == 669)
			num = 314;
		else if (T == 670)
			num = 315;
		else if (T == 671)
			num = 316;
		else if (T == 672)
			num = 317;
		else if (T == 673)
			num = 318;
		else if (T == 674)
			num = 319;
		else if (T == 675)
			num = 320;
		else if (T == 676)
			num = 321;

		if (T == 16) {
			num = 1;
			if (FX >= 36)
				num = 82;
		}
		else if (T == 415 || T == 500) {
			num = 6;
		}
		else if (T == 416 || T == 501) {
			num = 61;
		}
		else if (T == 417 || T == 502) {
			num = 242;
		}
		else if (T == 418 || T == 503) {
			num = 135;
		}
		else if (T == 474) {
			num = 18;
		}

		if (T == 1 || T == 17 || T == 38 || T == 39 || T == 41 || T == 43 || T == 44 || T == 481 || T == 482 || T == 483 || T == 48 || TSTONE(T) || T == 85 || T == 90 || T == 92 || T == 96 || T == 97 || T == 99 || T == 117 || T == 130 || T == 131 || T == 132 || T == 135 || T == 135 || T == 142 || T == 143 || T == 144 || T == 210 || T == 207 || T == 235 || T == 247 || T == 272 || T == 273 || T == 283 || T == 410 || T == 480 || T == 509 || T == 618 || T == 657 || T == 658 || T == 677 || T == 678 || T == 679)
			num = 1;

		if (T == 379)
			num = 257;

		if (T == 311)
			num = 207;

		if (T == 312)
			num = 208;

		if (T == 313)
			num = 209;

		if (T == 104)
			num = -1;

		if (T == 95 || T == 98 || T == 100 || T == 174 || T == 173)
			num = 6;

		if (T == 30 || T == 86 || T == 94 || T == 106 || T == 114 || T == 124 || T == 128 || T == 269)
			num = 7;

		if (T == 372)
			num = 242;

		if (T == 646)
			num = 29;

		if (T == 49)
			num = 29;

		if (T == 371)
			num = 243;

		if (T == 334)
			num = 7;

		switch (T) {
			case 10:
			case 11:
			case 87:
			case 89:
			case 93:
			case 139:
			case 209:
			case 319:
			case 320:
			case 386:
			case 387:
			case 390:
			case 405:
			case 406:
			case 411:
			case 412:
			case 419:
			case 420:
			case 421:
			case 422:
			case 423:
			case 424:
			case 425:
			case 428:
			case 429:
			case 441:
			case 442:
			case 445:
			case 446:
			case 447:
			case 448:
			case 449:
			case 450:
			case 451:
			case 452:
			case 453:
			case 455:
			case 456:
			case 457:
			case 462:
			case 463:
			case 464:
			case 465:
			case 466:
			case 468:
			case 476:
			case 486:
			case 487:
			case 489:
			case 490:
			case 491:
			case 493:
			case 494:
			case 497:
			case 510:
			case 511:
			case 520:
			case 521:
			case 522:
			case 523:
			case 524:
			case 525:
			case 526:
			case 527:
			case 531:
			case 545:
			case 547:
			case 548:
			case 560:
			case 564:
			case 565:
			case 567:
			case 572:
			case 579:
			case 591:
			case 592:
			case 593:
			case 594:
			case 613:
			case 614:
			case 621:
			case 622:
			case 623:
			case 624:
			case 630:
			case 631:
			case 656:
				num = -1;
				break;
			case 668:
				num = 0;
				break;
			case 407:
				num = 10;
				break;
			case 454:
				num = 139;
				break;
			case 41:
			case 481:
			case 677:
				num = 275;
				break;
			case 43:
			case 482:
			case 678:
				num = 276;
				break;
			case 44:
			case 483:
			case 679:
				num = 277;
				break;
			case 473:
				num = 82;
				break;
			case 472:
			case 546:
			case 557:
				num = 8;
				break;
			case 498:
				num = 30;
				break;
			case 517:
			case 687:
				num = 258;
				break;
			case 535:
			case 689:
				num = 299;
				break;
			case 537:
			case 690:
				num = 300;
				break;
			case 540:
			case 688:
				num = 301;
				break;
			case 626:
			case 691:
				num = 305;
				break;
			case 184: {
				int num2 = FX / 22;
				switch (num2) {
					case 5:
						num = 258;
						break;
					case 6:
						num = 299;
						break;
					case 7:
						num = 300;
						break;
					case 8:
						num = 301;
						break;
					case 9:
						num = 305;
						break;
					case 10:
						num = 267;
						break;
					default:
						num = 93 + num2;
						break;
				}

				break;
			}
			case 515:
				num = 96;
				break;
			case 516:
				num = 97;
				break;
			case 514:
				num = 95;
				break;
			case 513:
				num = 94;
				break;
			case 512:
				num = 93;
				break;
			case 541:
				num = 226;
				break;
			case 590:
				num = 1;
				break;
			case 583:
				num = ((GR(10, 49444u) != 0) ? 1 : 87);
				break;
			case 584:
				num = ((GR(10, 49447u) != 0) ? 1 : 86);
				break;
			case 585:
				num = ((GR(10, 49450u) != 0) ? 1 : 88);
				break;
			case 586:
				num = ((GR(10, 49453u) != 0) ? 1 : 89);
				break;
			case 587:
				num = ((GR(10, 49456u) != 0) ? 1 : 90);
				break;
			case 588:
				num = ((GR(10, 49459u) != 0) ? 1 : 91);
				break;
			case 589:
				num = ((GR(10, 49462u) != 0) ? 1 : 138);
				break;
			case 595:
				num = 78;
				break;
			case 596:
				num = 78;
				break;
			case 615:
				num = 78;
				break;
			case 616:
				num = 78;
				break;
			case 633:
				num = ((GR(6, 49477u) != 0) ? 237 : 36);
				break;
			case 637:
			case 638:
				num = 237;
				break;
			case 634:
				num = ((GR(10, 49484u) != 0) ? 36 : 31);
				if (GR(12, 49485u) == 0)
					num = 6;
				break;
		}

		if (TMOSS(T))
			num = ((T == 381) ? 258 : ((T == 534) ? 299 : ((T == 536) ? 300 : ((T == 539) ? 301 : ((T == 625) ? 305 : ((T != 627) ? (T - 179 + 93) : 267))))));

		if (T == 240) {
			int num3 = FX / 54;
			if (FY >= 54)
				num3 += 36 * (FY / 54);

			num = 7;
			if (num3 == 16 || num3 == 17)
				num = 26;

			if (num3 >= 46 && num3 <= 49)
				num = -1;
		}

		if (T == 241)
			num = 1;

		if (T == 242)
			num = -1;

		if (T == 529) {
			switch (TT(i, j + 1)) {
				case 116:
					num = 47;
					break;
				case 234:
					num = 125;
					break;
				case 112:
					num = 17;
					break;
				default:
					num = ((i >= 380 && i <= MAXX - 380) ? 289 : 290);
					break;
			}
		}

		if (T == 356)
			num = -1;

		if (T == 663)
			num = -1;

		if (T == 351)
			num = -1;

		if (T == 246)
			num = -1;

		if (T == 36)
			num = -1;

		if (T == 365)
			num = 239;

		if (T == 366)
			num = 30;

		if (T == 504)
			num = -1;

		if (T == 357 || T == 367 || T == 561)
			num = 236;

		if (T == 368 || T == 369 || T == 576)
			num = 240;

		if (T == 170)
			num = 196;

		if (T == 315)
			num = 225;

		if (T == 641)
			num = ((GR(2, 49566u) != 0) ? 161 : 243);

		if (T == 659)
			num = 308;

		if (T == 667)
			num = 308;

		if (T == 346)
			num = 128;

		if (T == 347)
			num = 117;

		if (T == 348)
			num = 42;

		if (T == 350)
			num = 226;

		if (T == 370)
			num = ((GR(2, 49587u) != 0) ? 23 : 6);

		if (T == 171)
			num = ((GR(2, 49590u) != 0) ? (-1) : 196);

		if (T == 326)
			num = 13;

		if (T == 327)
			num = 13;

		if (T == 345)
			num = 13;

		if (T == 458)
			num = 13;

		if (T == 459)
			num = 13;

		if (T == 336)
			num = 6;

		if (T == 340)
			num = 75;

		if (T == 341)
			num = 65;

		if (T == 342)
			num = 135;

		if (T == 343)
			num = 169;

		if (T == 344)
			num = 156;

		if (T == 328)
			num = 13;

		if (T == 329)
			num = 13;

		if (T == 507)
			num = 13;

		if (T == 508)
			num = 13;

		if (T == 562)
			num = -1;

		if (T == 571)
			num = 40;

		if (T == 563)
			num = -1;

		if (T == 330)
			num = 9;

		if (T == 331)
			num = 11;

		if (T == 332)
			num = 19;

		if (T == 333)
			num = 11;

		if (T == 101)
			num = -1;

		if (T == 19) {
			switch (FY / 18) {
				case 0:
					num = 7;
					break;
				case 1:
					num = 77;
					break;
				case 2:
					num = 78;
					break;
				case 3:
					num = 79;
					break;
				case 4:
					num = 26;
					break;
				case 5:
					num = 126;
					break;
				case 6:
					num = 275;
					break;
				case 7:
					num = 277;
					break;
				case 8:
					num = 276;
					break;
				case 9:
					num = 1;
					break;
				case 10:
					num = 214;
					break;
				case 11:
					num = 214;
					break;
				case 12:
					num = 214;
					break;
				case 13:
					num = 109;
					break;
				case 14:
					num = 13;
					break;
				case 15:
					num = 189;
					break;
				case 16:
					num = 191;
					break;
				case 17:
					num = 215;
					break;
				case 18:
					num = 26;
					break;
				case 19:
					num = 214;
					break;
				case 20:
					num = 4;
					break;
				case 21:
					num = 10;
					break;
				case 22:
					num = 32;
					break;
				case 23:
					num = 78;
					break;
				case 24:
					num = 147;
					break;
				case 25:
					num = 40;
					break;
				case 26:
					num = 226;
					break;
				case 27:
					num = 23;
					break;
				case 28:
					num = 240;
					break;
				case 29:
					num = 236;
					break;
				case 30:
					num = 68 + MR(3, 49754u);
					break;
				case 31:
					num = 10;
					break;
				case 32:
					num = 78;
					break;
				case 33:
					num = 148;
					break;
				case 34:
					num = 5;
					break;
				case 35:
					num = 80;
					break;
				case 37:
					num = 18;
					break;
				case 38:
					num = 6;
					break;
				case 39:
					num = 61;
					break;
				case 40:
					num = 242;
					break;
				case 41:
					num = 135;
					break;
				case 42:
					num = 287;
					break;
				case 44:
					num = 273;
					break;
				case 45:
					num = 243;
					break;
				case 46:
					num = 243;
					break;
				case 47:
					num = 36;
					break;
				case 48:
					num = 226;
					break;
				default:
					num = 1;
					break;
			}
		}

		if (T == 79) {
			int num4 = FY / 36;
			num = ((num4 == 0) ? 7 : ((num4 == 1) ? 77 : ((num4 == 2) ? 78 : ((num4 == 3) ? 79 : ((num4 == 4) ? 126 : ((num4 == 8) ? 109 : ((num4 < 9) ? 1 : (-1))))))));
		}

		if (T == 18) {
			switch (FX / 36) {
				case 0:
					num = 7;
					break;
				case 1:
					num = 77;
					break;
				case 2:
					num = 78;
					break;
				case 3:
					num = 79;
					break;
				case 4:
					num = 26;
					break;
				case 5:
					num = 40;
					break;
				case 6:
					num = 5;
					break;
				case 7:
					num = 26;
					break;
				case 8:
					num = 4;
					break;
				case 9:
					num = 126;
					break;
				case 10:
					num = 148;
					break;
				case 11:
				case 12:
				case 13:
					num = 1;
					break;
				case 14:
					num = 109;
					break;
				case 15:
					num = 126;
					break;
				default:
					num = -1;
					break;
			}
		}

		if (T == 14 || T == 87 || T == 88 || T == 469)
			num = -1;

		if (T >= 255 && T <= 261) {
			int num5 = T - 255;
			num = 86 + num5;
			if (num5 == 6)
				num = 138;
		}

		if (T >= 262 && T <= 268) {
			int num6 = T - 262;
			num = 86 + num6;
			if (num6 == 6)
				num = 138;
		}

		if (T == 178) {
			int num7 = FX / 18;
			num = 86 + num7;
			if (num7 == 6)
				num = 138;
		}

		if (T == 440) {
			switch (FX / 54) {
				case 0:
					num = 90;
					break;
				case 1:
					num = 88;
					break;
				case 2:
					num = 89;
					break;
				case 3:
					num = 87;
					break;
				case 4:
					num = 86;
					break;
				case 5:
					num = 91;
					break;
				case 6:
					num = 138;
					break;
				default:
					num = -1;
					break;
			}

			if (FY < 54)
				num = -1;
		}

		switch (T) {
			case 426:
			case 427:
				num = 90;
				break;
			case 430:
			case 435:
				num = 89;
				break;
			case 431:
			case 436:
				num = 88;
				break;
			case 432:
			case 437:
				num = 87;
				break;
			case 433:
			case 438:
				num = 86;
				break;
			case 434:
			case 439:
				num = 91;
				break;
			case 496:
				num = 109;
				break;
			case 549:
				num = 3;
				break;
			case 552:
				num = 32;
				break;
		}

		if (T == 186)
			num = ((FX <= 360) ? 26 : ((FX <= 846) ? 1 : ((FX <= 954) ? 9 : ((FX <= 1062) ? 11 : ((FX <= 1170) ? 10 : ((FX > 1332) ? ((FX > 1386) ? 80 : 10) : 0))))));

		if (T == 187) {
			if (FX <= 144)
				num = 1;
			else if (FX <= 306)
				num = 38;
			else if (FX <= 468)
				num = 36;
			else if (FX <= 738)
				num = 30;
			else if (FX <= 970)
				num = 1;
			else if (FX <= 1132)
				num = 148;
			else if (FX <= 1132)
				num = 155;
			else if (FX <= 1348)
				num = 1;
			else if (FX <= 1564)
				num = 0;
			else if (FX <= 1890)
				num = 250;
			else if (FX <= 2196)
				num = 240;
			else if (FX <= 2520)
				num = 236;
		}

		if (T == 647) {
			int num8 = FX / 54;
			if (num8 < 7)
				num = 26;
			else if (num8 < 16)
				num = 1;
			else if (num8 < 18)
				num = 9;
			else if (num8 < 20)
				num = 11;
			else if (num8 < 22)
				num = 10;
			else if (num8 < 26)
				num = 7;
			else if (num8 < 32)
				num = 80;
			else if (num8 < 35)
				num = 80;
		}

		if (T == 648) {
			int num9 = FX / 54;
			num9 += FY / 36 * 35;
			if (num9 < 3)
				num = 1;
			else if (num9 < 6)
				num = 38;
			else if (num9 < 9)
				num = 36;
			else if (num9 < 14)
				num = 30;
			else if (num9 < 17)
				num = 1;
			else if (num9 < 18)
				num = 1;
			else if (num9 < 21)
				num = 148;
			else if (num9 < 29)
				num = 155;
			else if (num9 < 35)
				num = 287;
			else if (num9 < 41)
				num = 240;
			else if (num9 < 47)
				num = 236;
			else if (num9 < 50)
				num = 0;
			else if (num9 < 52)
				num = 2;
			else if (num9 < 55)
				num = 26;
		}

		if (T == 105) {
			num = 1;
			if (FX >= 1548 && FX <= 1654 && FY < 54)
				num = 148;
		}

		if (T == 349)
			num = 1;

		if (T == 337 || T == 506)
			num = 1;

		if (T == 239) {
			int num10 = FX / 18;
			if (num10 == 0)
				num = 9;

			if (num10 == 1)
				num = 81;

			if (num10 == 2)
				num = 8;

			if (num10 == 3)
				num = 82;

			if (num10 == 4)
				num = 11;

			if (num10 == 5)
				num = 83;

			if (num10 == 6)
				num = 10;

			if (num10 == 7)
				num = 84;

			if (num10 == 8)
				num = 14;

			if (num10 == 9)
				num = 23;

			if (num10 == 10)
				num = 25;

			if (num10 == 11)
				num = 48;

			if (num10 == 12)
				num = 144;

			if (num10 == 13)
				num = 49;

			if (num10 == 14)
				num = 145;

			if (num10 == 15)
				num = 50;

			if (num10 == 16)
				num = 146;

			if (num10 == 17)
				num = 128;

			if (num10 == 18)
				num = 84;

			if (num10 == 19)
				num = 117;

			if (num10 == 20)
				num = 42;

			if (num10 == 21)
				num = -1;

			if (num10 == 22)
				num = 265;
		}

		if (T == 185) {
			if (FY == 18) {
				int num11 = FX / 36;
				if (num11 < 6)
					num = 1;
				else if (num11 < 16)
					num = 26;
				else if (num11 == 16)
					num = 9;
				else if (num11 == 17)
					num = 11;
				else if (num11 == 18)
					num = 10;
				else if (num11 == 19)
					num = 86;
				else if (num11 == 20)
					num = 87;
				else if (num11 == 21)
					num = 88;
				else if (num11 == 22)
					num = 89;
				else if (num11 == 23)
					num = 90;
				else if (num11 == 24)
					num = 91;
				else if (num11 < 31)
					num = 80;
				else if (num11 < 33)
					num = 7;
				else if (num11 < 34)
					num = 8;
				else if (num11 < 38)
					num = 30;
				else if (num11 < 41)
					num = 1;
				else if (num11 < 47)
					num = 287;
				else if (num11 < 53)
					num = 240;
				else if (num11 < 59)
					num = 236;
			}
			else {
				int num12 = FX / 18;
				if (num12 < 6)
					num = 1;
				else if (num12 < 12)
					num = 0;
				else if (num12 < 28)
					num = 26;
				else if (num12 < 33)
					num = 1;
				else if (num12 < 36)
					num = 0;
				else if (num12 < 48)
					num = 80;
				else if (num12 < 54)
					num = 30;
				else if (num12 < 60)
					num = 287;
				else if (num12 < 66)
					num = 240;
				else if (num12 < 72)
					num = 236;
				else if (num12 < 73)
					num = 0;
				else if (num12 < 77)
					num = 32;
			}
		}

		if (T == 649) {
			int num13 = FX / 36 + FY / 18 * 53;
			if (num13 < 6)
				num = 1;
			else if (num13 < 16)
				num = 26;
			else if (num13 == 16)
				num = 9;
			else if (num13 == 17)
				num = 11;
			else if (num13 == 18)
				num = 10;
			else if (num13 == 19)
				num = 86;
			else if (num13 == 20)
				num = 87;
			else if (num13 == 21)
				num = 88;
			else if (num13 == 22)
				num = 89;
			else if (num13 == 23)
				num = 90;
			else if (num13 == 24)
				num = 91;
			else if (num13 < 31)
				num = 80;
			else if (num13 < 33)
				num = 7;
			else if (num13 < 34)
				num = 8;
			else if (num13 < 38)
				num = 30;
			else if (num13 < 41)
				num = 1;
			else if (num13 < 47)
				num = 287;
			else if (num13 < 53)
				num = 240;
			else if (num13 < 59)
				num = 236;
			else if (num13 < 62)
				num = 0;
			else if (num13 < 65)
				num = 32;
		}

		if (T == 650) {
			int num14 = FX / 18;
			if (num14 < 6)
				num = 1;
			else if (num14 < 12)
				num = 0;
			else if (num14 < 28)
				num = 26;
			else if (num14 < 33)
				num = 1;
			else if (num14 < 36)
				num = 0;
			else if (num14 < 48)
				num = 80;
			else if (num14 < 54)
				num = 30;
			else if (num14 < 60)
				num = 287;
			else if (num14 < 66)
				num = 240;
			else if (num14 < 72)
				num = 236;
			else if (num14 < 73)
				num = 0;
			else if (num14 < 77)
				num = 32;
		}

		if (T == 237)
			num = 148;

		if (T == 157)
			num = 77;

		if (T == 158 || T == 232 || T == 383 || T == 575)
			num = 78;

		if (T == 159)
			num = 78;

		if (T == 15)
			num = -1;

		if (T == 191)
			num = 7;

		if (T == 5) {
			num = 7;
			if (i > 5 && i < MAXX - 5) {
				int num15 = i;
				int k = j;
				if (FX == 66 && FY <= 45)
					num15++;

				if (FX == 88 && FY >= 66 && FY <= 110)
					num15--;

				if (FX == 22 && FY >= 132 && FY <= 176)
					num15--;

				if (FX == 44 && FY >= 132 && FY <= 176)
					num15++;

				if (FX == 44 && FY >= 132 && FY <= 176)
					num15++;

				if (FX == 44 && FY >= 198)
					num15++;

				if (FX == 66 && FY >= 198)
					num15--;

				for (; 1 && (!TA(num15, k) || !TSOLID(TT(num15, k))); k++) {
				}

				if (1) {
					if (TA(num15, k) && TT(num15, k) == 23)
						num = 77;

					if (TA(num15, k) && TT(num15, k) == 661)
						num = 77;

					if (TA(num15, k) && TT(num15, k) == 60)
						num = 78;

					if (TA(num15, k) && TT(num15, k) == 70)
						num = 26;

					if (TA(num15, k) && TT(num15, k) == 109)
						num = 79;

					if (TA(num15, k) && TT(num15, k) == 199)
						num = 121;

					if (TA(num15, k) && TT(num15, k) == 662)
						num = 121;

					// Extra patch context.
					if (TA(num15, k) && TT(num15, k) == 147)
						num = 122;

/* TileLoader.TreeDust(Main.tile[num15, k], ref num); (no mods) */
				}
			}
		}

		if (T == 323) {
			num = 215;
			if (i > 5 && i < MAXX - 5) {
				int l;
				for (l = j; 1 && (!TA(i, l) || !TSOLID(TT(i, l))); l++) {
				}

				if (1) {
					if (TA(i, l) && TT(i, l) == 234)
						num = 121;

					if (TA(i, l) && TT(i, l) == 116)
						num = 79;

					// Extra patch context.
					if (TA(i, l) && TT(i, l) == 112)
						num = 77;

/* TileLoader.PalmTreeDust(Main.tile[i, l], ref num); (no mods) */
				}
			}
		}

		if (T == 137) {
			switch (FY / 18) {
				default:
					num = 1;
					break;
				case 1:
				case 2:
				case 3:
				case 4:
					num = 148;
					break;
				case 5:
					num = 1;
					break;
			}
		}

		if (T == 443)
			num = 1;

		if (T == 444)
			num = -1;

		if (T == 212)
			num = -1;

		if (T == 213)
			num = 129;

		if (T == 214)
			num = 1;

		if (T == 215)
			num = -6;

		if (T == 325)
			num = 81;

		if (T == 251)
			num = 189;

		if (T == 252)
			num = 190;

		if (T == 253)
			num = 191;

		if (T == 254) {
			if (FX < 72) {
				num = 3;
			}
			else if (FX < 108) {
				num = 3;
				if (GR(3, 50425u) == 0)
					num = 189;
			}
			else if (FX < 144) {
				num = 3;
				if (GR(2, 50430u) == 0)
					num = 189;
			}
			else {
				num = 3;
				if (GR(4, 50435u) != 0)
					num = 189;
			}
		}

		if (T == 467)
			num = -1;

		if (T == 21)
			num = ((FX >= 1008) ? (-1) : ((FX >= 612) ? 11 : ((FX >= 576) ? 148 : ((FX >= 540) ? 26 : ((FX >= 504) ? 126 : ((FX >= 468) ? 116 : ((FX >= 432) ? 7 : ((FX >= 396) ? 11 : ((FX >= 360) ? 10 : ((FX >= 324) ? 79 : ((FX >= 288) ? 78 : ((FX >= 252) ? 77 : ((FX >= 216) ? 1 : ((FX >= 180) ? 7 : ((FX >= 108) ? 37 : ((FX < 36) ? 7 : 10))))))))))))))));

		if (T == 382)
			num = 3;

		if (T == 2 || T == 477)
			num = ((GR(2, 50450u) != 0) ? 2 : 0);

		if (T == 127)
			num = 67;

		if (T == 91)
			num = -1;

		if (T == 198)
			num = 109;

		if (T == 26)
			num = ((FX < 54) ? 8 : 5);

		if (T == 34)
			num = -1;

		if (T == 6)
			num = 8;

		if (T == 7 || T == 47 || T == 284 || T == 682)
			num = 9;

		if (T == 8 || T == 45 || T == 102 || T == 680)
			num = 10;

		if (T == 9 || T == 42 || T == 46 || T == 126 || T == 136 || T == 681)
			num = 11;

		if (T == 166 || T == 175)
			num = 81;

		if (T == 167)
			num = 82;

		if (T == 168 || T == 176)
			num = 83;

		if (T == 169 || T == 177)
			num = 84;

		if (T == 199 || T == 662)
			num = 117;

		if (T == 205)
			num = 125;

		if (T == 201)
			num = 125;

		if (T == 211)
			num = 128;

		if (T == 227) {
			switch (FX / 34) {
				case 0:
				case 1:
					num = 26;
					break;
				case 3:
					num = 3;
					break;
				case 2:
				case 4:
				case 5:
				case 6:
					num = 40;
					break;
				case 7:
					num = 117;
					break;
				case 8:
					num = 17;
					break;
				case 9:
					num = 6;
					break;
				case 10:
					num = 3;
					break;
				case 11:
					num = 26;
					break;
			}
		}

		if (T == 204 || T == 478) {
			num = 117;
			if (GR(2, 50538u) == 0)
				num = 1;
		}

		if (T == 203)
			num = 117;

		if (T == 243)
			num = ((GR(2, 50546u) != 0) ? 13 : 7);

		if (T == 219)
			num = -1;

		if (T == 642)
			num = -128;

		if (T == 244)
			num = ((GR(2, 50555u) == 0) ? 1 : 13);

		if (T == 597) {
			num = -1;
		}
		else if ((T >= 358 && T <= 364) || (T >= 275 && T <= 282) || T == 285 || T == 286 || (T >= 288 && T <= 297) || (T >= 316 && T <= 318) || T == 298 || T == 299 || T == 309 || T == 310 || T == 339 || T == 538 || T == 413 || T == 414 || T == 505 || T == 521 || T == 522 || T == 523 || T == 524 || T == 525 || T == 526 || T == 527 || T == 532 || T == 543 || T == 544 || T == 550 || T == 551 || T == 533 || T == 553 || T == 554 || T == 555 || T == 556 || T == 558 || T == 559 || T == 542 || T == 391 || T == 394 || T == 392 || T == 393 || T == 568 || T == 569 || T == 570 || T == 582 || T == 580 || T == 598 || T == 599 || T == 600 || T == 601 || T == 602 || T == 603 || T == 604 || T == 605 || T == 606 || T == 607 || T == 608 || T == 609 || T == 610 || T == 611 || T == 612 || T == 619 || T == 620 || T == 629 || T == 632 || T == 640 || T == 643 || T == 644 || T == 645) {
			num = 13;
			if (GR(3, 50562u) != 0)
				num = -1;
		}

		if (T == 13)
			num = ((FX < 90) ? 13 : (-1));

		if (T == 189)
			num = 16;

		if (T == 460)
			num = 16;

		if (T == 530) {
			switch (TT(i, j + 2 - FY / 18)) {
				case 116:
					num = 47;
					break;
				case 234:
					num = 125;
					break;
				case 112:
					num = 17;
					break;
				default:
					num = ((FX >= 270) ? 291 : 40);
					break;
			}
		}

		if (T == 518) {
			if (FY == 0)
				num = 3;
			else if (FY == 18)
				num = 47;
			else if (FY == 36)
				num = 40;
		}
		else if (T == 519) {
			if (FY == 0)
				num = 3;
			else if (FY == 18)
				num = 40;
			else if (FY == 36)
				num = 47;
			else if (FY == 54)
				num = 125;
			else if (FY == 72)
				num = 17;
			else if (FY == 90)
				num = 26;
		}
		else if (T == 636) {
			num = 17;
		}
		else if (T == 528) {
			num = 26;
		}

		if (T == 12)
			num = 12;

		if (T == 639)
			num = 48;

		if (T == 3 || T == 73)
			num = 3;

		if (T == 54)
			num = 13;

		if (T == 22 || T == 140)
			num = 14;

		if (T == 78)
			num = 22;

		if (T == 28 || T == 653) {
			num = 22;
			if (FY >= 72 && FY <= 90)
				num = 1;

			if (FY >= 144 && FY <= 234)
				num = 48;

			if (FY >= 252 && FY <= 358)
				num = 85;

			if (FY >= 360 && FY <= 466)
				num = 26;

			if (FY >= 468 && FY <= 574)
				num = 36;

			if (FY >= 576 && FY <= 790)
				num = 18;

			if (FY >= 792 && FY <= 898)
				num = 5;

			if (FY >= 900 && FY <= 1006)
				num = 0;

			if (FY >= 1008 && FY <= 1114)
				num = 148;

			if (FY >= 1116 && FY <= 1222)
				num = 241;

			if (FY >= 1224 && FY <= 1330)
				num = 287;
		}

		if (T == 163)
			num = 118;

		if (T == 164)
			num = 119;

		if (T == 200)
			num = 120;

		if (T == 221 || T == 248)
			num = 144;

		if (T == 222 || T == 249)
			num = 145;

		if (T == 223 || T == 250)
			num = 146;

		if (T == 224)
			num = 149;

		if (T == 225)
			num = 147;

		if (T == 229)
			num = 153;

		if (T == 231) {
			num = 153;
			if (GR(3, 50704u) == 0)
				num = 26;
		}

		if (T == 226)
			num = 148;

		if (T == 103)
			num = -1;

		if (T == 29)
			num = 23;

		if (T == 40)
			num = 28;

		if (T == 50)
			num = 22;

		if (T == 51)
			num = 30;

		if (T == 52 || T == 353)
			num = 3;

		if (T == 53 || T == 81 || T == 151 || T == 202 || T == 274 || T == 495)
			num = 32;

		if (T == 56 || T == 152)
			num = 37;

		if (T == 75 || T == 683)
			num = 109;

		if (T == 57 || T == 119 || T == 141 || T == 234 || T == 635 || T == 654)
			num = 36;

		if (T == 59 || T == 120)
			num = 38;

		if (T == 61 || T == 62 || T == 74 || T == 80 || T == 188 || T == 233 || T == 236 || T == 384 || T == 652 || T == 651)
			num = 40;

		if (T == 485)
			num = 32;

		if (T == 238)
			num = ((GR(3, 50751u) != 0) ? 166 : 167);

		if (T == 69)
			num = 7;

		if (T == 655)
			num = 166;

		if (T == 71 || T == 72 || T == 190 || T == 578)
			num = 26;

		if (T == 70)
			num = 17;

		if (T == 112)
			num = 14;

		if (T == 123)
			num = 53;

		if (T == 161)
			num = 80;

		if (T == 206)
			num = 80;

		if (T == 162)
			num = 80;

		if (T == 165) {
			switch (FX / 54) {
				case 0:
					num = 80;
					break;
				case 1:
					num = 1;
					break;
				case 2:
					num = 30;
					break;
				case 3:
					num = 147;
					break;
				case 4:
					num = 1;
					break;
				case 5:
					num = 14;
					break;
				case 6:
					num = 117;
					break;
				case 7:
					num = 250;
					break;
				case 8:
					num = 240;
					break;
				case 9:
					num = 236;
					break;
				default:
					num = 1;
					break;
			}
		}

		if (T == 666)
			num = 322;

		if (T == 193)
			num = 4;

		if (T == 194)
			num = 26;

		if (T == 195)
			num = 5;

		if (T == 196)
			num = 108;

		if (T == 460)
			num = 108;

		if (T == 197)
			num = 4;

		if (T == 153)
			num = 26;

		if (T == 154)
			num = 32;

		if (T == 155)
			num = 2;

		if (T == 156)
			num = 1;

		if (T == 116 || T == 118 || T == 147 || T == 148)
			num = 51;

		if (T == 109 || T == 492)
			num = ((GR(2, 50855u) != 0) ? 47 : 0);

		if (T == 110 || T == 113 || T == 115)
			num = 47;

		if (T == 107 || T == 121 || T == 685)
			num = 48;

		if (T == 108 || T == 122 || T == 146 || T == 686)
			num = 49;

		if (T == 111 || T == 145 || T == 150)
			num = 50;

		if (T == 133) {
			num = 50;
			if (FX >= 54)
				num = 146;
		}

		if (T == 134) {
			num = 49;
			if (FX >= 36)
				num = 145;
		}

		if (T == 149)
			num = 49;

		if (TALCH(T)) {
			int num16 = FX / 18;
			if (num16 == 0)
				num = 3;

			if (num16 == 1)
				num = 3;

			if (num16 == 2)
				num = 7;

			if (num16 == 3)
				num = 17;

			if (num16 == 4)
				num = 289;

			if (num16 == 5)
				num = 6;

			if (num16 == 6)
				num = 224;
		}

		if (T == 58 || T == 76 || T == 77 || T == 684)
			num = ((GR(2, 50909u) != 0) ? 25 : 6);

		if (T == 37)
			num = ((GR(2, 50912u) != 0) ? 23 : 6);

		if (T == 32)
			num = ((GR(2, 50915u) != 0) ? 24 : 14);

		if (T == 352)
			num = ((GR(3, 50918u) != 0) ? 125 : 5);

		if (T == 23 || T == 24 || T == 661)
			num = ((GR(2, 50921u) != 0) ? 17 : 14);

		if (T == 25 || T == 31)
			num = ((T == 31 && FX >= 36) ? 5 : ((GR(2, 50924u) != 0) ? 1 : 14));

		if (T == 20) {
			switch (FX / 54) {
				case 1:
					num = 122;
					break;
				case 2:
					num = 78;
					break;
				case 3:
					num = 77;
					break;
				case 4:
					num = 121;
					break;
				case 5:
					num = 79;
					break;
				default:
					num = 7;
					break;
			}
		}

		if (T == 27)
			num = ((GR(2, 50950u) != 0) ? 19 : 3);

		if (T == 129) {
			if (FX >= 324)
				num = 69;

			num = ((FX != 0 && FX != 54 && FX != 108) ? ((FX != 18 && FX != 72 && FX != 126) ? 70 : 69) : 68);
		}

		if (T == 385)
			num = GR2(68, 71, 50960u);

		if (T == 4) {
			int num17 = FY / 22; /* (int)MathHelper.Clamp(frameY / 22, 0f, TorchID.Count - 1) */
			if (num17 < 0) num17 = 0;
			if (num17 > 23) num17 = 23;
			num = k_torch_dust[num17];
		}

		if (T == 35) {
			num = 189;
			if (FX < 36 && GR(2, 50969u) == 0)
				num = 6;
		}

		if ((T == 34 || T == 42) && GR(2, 50973u) == 0)
			num = 6;

		if (T == 270)
			num = -1;

		if (T == 271)
			num = -1;

		if (T == 581)
			num = -1;

		if (T == 660)
			num = -1;

		if (T == 79 || T == 90 || T == 101)
			num = -1;

		if (T == 33 || T == 34 || T == 42 || T == 93 || T == 100)
			num = -1;

		if (T == 321 || T == 574)
			num = 214;

		if (T == 322)
			num = 215;

		if (T == 635)
			num = 36;

    return num;
}

static int dust_at(tr_tick_sim_t *sim, float x, float y, int32_t type, int32_t alpha,
                   uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca, float scale,
                   int32_t *slot)
{
    return tr_npc_dust_new(sim, x, y, 16, 16, type, 0.0f, 0.0f, alpha, cr, cg, cb, ca,
                           scale, slot);
}

/* The slot variant returns the dust index KillTile_MakeTileDust returns
 * (6000 when none). Critters lane, for Projectile.AI_135_OgreStomp. */
int tr_world_make_tile_dust_slot(tr_tick_sim_t *sim, int32_t i, int32_t j, int32_t T,
                                 int32_t FX, int32_t FY, int32_t LIQ, int32_t *slotp)
{
    int32_t num = make_tile_dust_type(sim, i, j, T, FX, FY, LIQ);
    int flag;
    float x = (float)(i * 16);
    float y = (float)(j * 16);
    uint8_t dr = (uint8_t)sim->world.disco_r;
    uint8_t dg = (uint8_t)sim->world.disco_g;
    uint8_t db = (uint8_t)sim->world.disco_b;
    int rc;

    *slotp = 6000;

    /* WorldGen.cs 51003-51087. */
    flag = T == 178 || T == 440;
    if (T == 178 || (uint32_t)(T - 426) <= 1u || (uint32_t)(T - 430) <= 10u)
        flag = 1;
    if (num < 0)
        return TR_TICK_OK;
    if (T == 627 || T == 628 || (T == 184 && FX / 22 == 10)) {
        rc = dust_at(sim, x, y, num, 0, dr, dg, db, 255, 1.0f, slotp);
        if (rc != TR_TICK_OK) return rc;
        tr_npc_dust_set_bool(sim, *slotp, "noGravity", 1);
        return tr_npc_dust_set_bool(sim, *slotp, "noLightEmittence", 1);
    }
    if (T == 518) {
        const tr_world_t *w = wu_wc(sim);
        int32_t num19 = LIQ / 16 - 3;
        if (wu_in_array(w, i, j - 1) && wu_active(w, i, j - 1)
            && sim->world.tile_solid[wu_type(w, i, j - 1)] && !sim->world.tile_solid_top[wu_type(w, i, j - 1)]
            && !wu_half(w, i, j - 1) && wu_slope(w, i, j - 1) == 0 && !wu_inactive(w, i, j - 1)
            && num19 > 8)
            num19 = 8;
        return dust_at(sim, x, (float)(j * 16 - num19), num, 0, 0, 0, 0, 0, 1.0f, slotp);
    }
    if (T == 352 && num == 5) {
        rc = dust_at(sim, x, y, 5, 100, 0, 0, 0, 0, 1.0f, slotp);
        if (rc != TR_TICK_OK) return rc;
        tr_npc_dust_set_f32(sim, *slotp, "scale", 1.5f);
        tr_npc_dust_set_bool(sim, *slotp, "noGravity", 1);
        tr_npc_dust_scale_velocity(sim, *slotp, 1.65f, 1.65f);
        return tr_npc_dust_set_f32(sim, *slotp, "fadeIn", 1.6f);
    }
    if (T == 160 || T == 692) {
        rc = dust_at(sim, x, y, 66, 100, dr, dg, db, 255, 0.75f, slotp);
        if (rc != TR_TICK_OK) return rc;
        return tr_npc_dust_set_bool(sim, *slotp, "noGravity", 1);
    }
    if (T == 323)
        return dust_at(sim, (float)(i * 16 + FY), y, num, 0, 0, 0, 0, 0, 1.0f, slotp);
    if (T == 314) {
        /* WorldGen.cs 51048-51053. Velocity args draw genRand x then y. */
        int32_t vx = GR2(-2, 3, 51049u);
        int32_t vy = GR2(-2, 3, 51049u);
        float sc;
        rc = tr_npc_dust_new(sim, x, y, 16, 16, 213, (float)vx, (float)vy, 0, 0, 0, 0, 0,
                             1.0f, slotp);
        if (rc != TR_TICK_OK) return rc;
        rc = tr_npc_dust_set_bool(sim, *slotp, "noGravity", 1);
        if (rc != TR_TICK_OK) return rc;
        sc = tr_npc_dust_get_scale(sim, *slotp);
        return tr_npc_dust_set_f32(sim, *slotp, "fadeIn",
                                   sc + 1.0f + 0.01f * (float)GR2(0, 51, 51051u));
    }
    if (flag) {
        rc = dust_at(sim, x, y, num, 75, 0, 0, 0, 0, 0.75f, slotp);
        if (rc != TR_TICK_OK) return rc;
        return tr_npc_dust_set_bool(sim, *slotp, "noLight", 1);
    }
    if (T == 193 || (T == 18 && num == 4) || (T == 19 && num == 4))
        return dust_at(sim, x, y, num, 75, 0, 80, 255, 100, 0.75f, slotp);
    if (T == 197)
        return dust_at(sim, x, y, num, 75, 97, 200, 255, 100, 0.75f, slotp);
    if (T == 185 && num >= 86 && num <= 91) {
        rc = dust_at(sim, x, y, num, 75, 0, 0, 0, 0, 0.75f, slotp);
        if (rc != TR_TICK_OK) return rc;
        return tr_npc_dust_set_bool(sim, *slotp, "noLight", 1);
    }
    if (T == 4 && num == 66) {
        /* new Color(float, float, float): r/255f etc round back to the
         * same bytes. */
        rc = dust_at(sim, x, y, num, 0, dr, dg, db, 255, 1.0f, slotp);
        if (rc != TR_TICK_OK) return rc;
        return tr_npc_dust_set_bool(sim, *slotp, "noGravity", 1);
    }
    if (num == 139)
        return dust_at(sim, x, y, num + MR(4, 51081u), 0, 0, 0, 0, 0, 1.0f, slotp);
    return dust_at(sim, x, y, num, 0, 0, 0, 0, 0, 1.0f, slotp);
}

int tr_world_make_tile_dust(tr_tick_sim_t *sim, int32_t i, int32_t j, int32_t T,
                            int32_t FX, int32_t FY, int32_t LIQ)
{
    int32_t slot;
    return tr_world_make_tile_dust_slot(sim, i, j, T, FX, FY, LIQ, &slot);
}
