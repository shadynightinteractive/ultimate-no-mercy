// lifted_origtier.inc: the originals tier -- the game's own functions the mod replaced and has let go, converted and
// proved apart from lifted.cpp (tools/lift/lift.py LIFT_ORIGINALS; tables through a base: tools/lift/table_bases.py,
// LIFT_BASES). WRITTEN BY tools/lift/lift.py origtier-release from those proofs only: never edit it (native_overrides.py
// apply refuses any text but the one recorded in tools/lift/known_origtier.txt). lifted.cpp includes it after
// lifted_changed.inc, so the compiler sees one translation unit.
// 294 functions.

#include "lift_bases.h"   // (the table bases: tools/lift/table_bases.py)
LiftBases lift_bases;   // (each at its default, the game's own table, until the exe moves it)

#include "lifted_overrides.h"   // (native overrides: tools/lift/native_overrides.json)

extern "C" void __osSiRawStartDma_recomp(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000062C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800007D4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000093C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800015B4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000161C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80001684(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80001AA4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80001E08(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80002268(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800022D8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80002400(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80003050(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800030F4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80003754(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800037BC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800037EC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000390C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800039BC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80003BD0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80003C94(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80003D64(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80003F3C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000423C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800043D0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80004714(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800049E8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80004EE8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000567C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80007F94(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800083BC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80008468(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000A3B8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000A4DC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000A690(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000A830(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000A888(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000AAF4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000AB64(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000AB9C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000AD94(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000ADFC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000AE38(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000AE78(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000AEC8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000AEE8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000AFD4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000B168(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000B1C4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000B4B8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000B530(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000B5E8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000B60C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000B780(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000B834(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000B914(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000BBD0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000C548(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000C58C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000CA18(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000CAF8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000D284(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000D3F0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000D3F8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000DEC4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000E014(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8000E4BC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80010314(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800105B4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001062C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80010C84(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80010E50(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80010FC4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80010FD4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80011270(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80011324(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80011A54(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80011AC0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80012130(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80012994(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80012A8C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80012B24(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80012BE0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80012F48(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80013234(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800132D8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800135D0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80013860(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80013EB0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80013FD4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80014494(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80014F5C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800151A0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80015540(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800159FC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80015B68(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80015D54(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80016D2C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80017160(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80017190(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800173C0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80017444(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80017780(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80017C64(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800181F4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80018338(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80018510(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001858C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800186D4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800187B0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80018808(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80018888(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800188FC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80019550(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80019890(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800199CC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80019B38(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80019C54(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80019D88(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001A6AC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001A97C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001AC44(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001AEE0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001AF80(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001B08C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001B0B8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001B190(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001B1D8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001B320(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001B548(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001C62C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001CD34(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001D4D4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001D8EC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001DA6C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001DB4C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001E488(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001E7A4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001EB18(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001EFB0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001F088(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001F1C4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001F1F0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001F264(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8001F2D8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80020B58(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8002173C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800225BC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80022B98(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8002312C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800231A4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80024F84(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80025674(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80025F40(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800266D0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80026798(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80027214(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80027494(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80027778(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8002782C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80027884(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80027D38(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8002B12C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80034310(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800346B4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8003490C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800349C0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80036110(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80036140(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80036710(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80036A30(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80036AD0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80037394(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80037400(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80037430(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80038900(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80038A00(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80038AC0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80038B20(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8003B440(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8003BF40(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8003D7C0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800DABC0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800DB0D0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800DBD40(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800DC3C0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800DCB14(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800DD6C4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800DD6F4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800DD740(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800DE58C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800DF28C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800DF3BC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800E06D8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800E0F14(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800E0FB4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800E1D7C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800E1DA8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800E1FE0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800E2344(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800E299C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800E2AC0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800E2BC0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800E30B8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800E31C4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800E347C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800E450C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800EB5E0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800EB6D4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800EB704(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800EB948(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800EBA84(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800EC354(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800EC484(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800EC880(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800EC8EC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800ECA54(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800ECCF4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800ED9C4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800EDCF4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800F0D04(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800F0DA4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800F0E78(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800FCBB0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800FCEB4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800FCF74(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800FD040(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800FD128(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800FD188(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80108548(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80108550(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80108954(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801089E8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80108D8C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801091F0_ovl_c(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801091FC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80109264(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80109324(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8010972C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8010990C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801099A8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80109A34(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80109B84(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80109EF8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80109F08(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8010A2E8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8010A894(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8010A908(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8010AC5C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8010B05C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8010B1C8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8010B5A8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8010BE34(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8010BF14(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8010C650(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8010C998(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8010CC10(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8010D874(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80110698(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80110DF4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80110F58(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801112F0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801118E0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80111910(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80112074(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80112DD8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80113B2C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80113DB4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80114294(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80114DBC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80115C28(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80115E0C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80115E54(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80116194(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80116378(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801166B8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011723C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80117438(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80117EB0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80118A20(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80119328(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011AF2C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011B2CC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011B38C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011B46C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011B5E8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011B62C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011B674(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011B760(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011B87C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011BD60(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011C004(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011C5D4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011CB64(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011CD3C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011CD58(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011CE80(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011D05C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011D05C_ovl_b(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011D1A4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011D2F8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011D5C8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011D894(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011DC30(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011E128(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011E304(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011E3AC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801202F4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80120398(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801203D0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012069C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80121330(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80122D88(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80122FBC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801240AC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80124148(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012BE50(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012C00C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012C070(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012C928(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012C9B0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012D2A0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012D2EC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012D404(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012D5A4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012DDD8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012DFF4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012E040(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012E0F0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012E13C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012E294(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012E2F4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012E374(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012E434(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012E578(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012EA74(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012EA9C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012EAC4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012EC28(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012EC5C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012ECA0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012ED58(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012EE14(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012EE4C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012EF14(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012F000(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012F050(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012F660(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012F848(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012FABC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80130364(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8013111C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80131BA0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80131BB4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80131BD0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80131C40(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80131DC8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80132D88(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80133478(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80134420(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80134698(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80134760(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80134830(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80135534(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801356A4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80135728(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80137064(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801370FC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80137160(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801371EC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80137318(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801373E4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80137468(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8013765C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80137714(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80138360(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80138E30(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80138E80(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80138FF4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801390A8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8013A738(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8013AB54(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8013B0D8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8013BABC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8013DCA4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8013F820(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8014000C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80140104(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801409D4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80140D08(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801415C0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80141880(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8014194C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80141D70(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80142780(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80142CB4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80142E24(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80142E80(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801430DC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80143698(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801445CC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801445F8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80144FF0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80146180(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80146610(uint8_t* rdram, recomp_context* ctx);
extern "C" void osCartRomInit_recomp(uint8_t* rdram, recomp_context* ctx);
extern "C" void osEPiStartDma_recomp(uint8_t* rdram, recomp_context* ctx);
extern "C" void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
extern "C" void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);
extern "C" void rw_rumble_fill(uint8_t* rdram, recomp_context* ctx);
extern "C" void rw_slt_v0_a0_k358(uint8_t* rdram, recomp_context* ctx);
extern "C" void rw_snap_v0(uint8_t* rdram, recomp_context* ctx);

namespace game {

// func_80000450: the mod replaced it; taken over WHOLE by native::rom_nop_80000450 (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ 1-instruction nop stub. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80000450(recomp_context* ctx);

// func_800004D0: the mod replaced it; taken over WHOLE by native::rom_boot_idle_thread (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ boot idle thread (PI/VI/main thread init). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800004D0(recomp_context* ctx);

// func_80001580: the mod replaced it; taken over WHOLE by native::hooks_camera_build (exe/WWFNoMercyRecomp/src/main/native/native_aki_mods.cpp: our own copy of its converted text, changed) -- frame camera matrix build applying QA/Lumberjack camera and aki_camera free-fly override natively (replaces mod/gen/patches.py func_80001580 and aki_camera hooks). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80001580(recomp_context* ctx, s32 arg1, s32 arg2);

// func_800017D0: the mod replaced it; taken over WHOLE by native::rom_centre_draw_object_on_mesh (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ centre_draw_object_on_mesh (func_800017D0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800017D0(recomp_context* ctx);

// func_800024F8: the mod replaced it; taken over WHOLE by native::rom_draw_node_in_view (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ frustum visibility cull with widescreen horizontal scale. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800024F8(recomp_context* ctx);

// func_800028B4: the mod replaced it; taken over WHOLE by native::gameplay_scene_emit (exe/WWFNoMercyRecomp/src/main/native/native_gameplay.cpp: our own copy of its converted text, changed) -- scene draw-item display list emitter calling arcade_scene_emit_native and mod scene hooks natively (replaces RECOMP_PATCH func_800028B4). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_800028B4(recomp_context* ctx, P<P<void>> arg0, s32 arg1, s32 arg2);

// func_80002BB4: the mod replaced it; taken over WHOLE by native::hooks_frame_list_begin (exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp: our own copy of its converted text, changed) -- frame display list begin calling view/dl_big/draw/tron begin and emitting F3DEX2 prologue natively (replaces RECOMP_HOOK func_80002BB4). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80002BB4(recomp_context* ctx);

// func_80002DE4: the mod replaced it; taken over WHOLE by native::hooks_frame_list_end (exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp: our own copy of its converted text, changed) -- frame display list end calling view_frame/dl_big_end/dl_big_done around proved body natively (replaces RECOMP_HOOK/RETURN func_80002DE4). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80002DE4(recomp_context* ctx);

// func_80002FA4: the mod replaced it; taken over WHOLE by native::rom_build_frame (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ build_frame (func_80002FA4). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80002FA4(recomp_context* ctx);

// func_800037EC: the mod replaced it; taken over WHOLE by native::media_play_sound (exe/WWFNoMercyRecomp/src/main/native/native_media.cpp: our own copy of its converted text, changed) -- music bank sound player with native entrance theme/video dispatch and extended sound bank natively (replaces RECOMP_PATCH func_800037EC). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_800037EC(recomp_context* ctx, s32 arg0);

// func_80003BD0: the mod replaced it; taken over WHOLE by native::files_info (exe/WWFNoMercyRecomp/src/main/native/native_files.cpp: our own copy of its converted text, changed) -- ROM and extended/pool file metadata lookup migrated natively from mod/src/files.c (replaces RECOMP_PATCH func_80003BD0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80003BD0(recomp_context* ctx);

// func_80003C94: the mod replaced it; taken over WHOLE by native::files_read (exe/WWFNoMercyRecomp/src/main/native/native_files.cpp: our own copy of its converted text, changed) -- ROM and extended file loader with stock folder photo overlay and Titantron carrier frame swap natively (replaces RECOMP_PATCH func_80003C94). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: P<void> func_80003C94(recomp_context* ctx, P<void> arg0, s32 arg1, s32 arg2);

// func_80004EE8: the mod replaced it; taken over WHOLE by native::gameplay_save_write (exe/WWFNoMercyRecomp/src/main/native/native_gameplay.cpp: our own copy of its converted text, changed) -- save image writer wrapping save_sanitize and save_restore natively (replaces mod/gen/patches.py func_80004EE8). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_80004EE8(recomp_context* ctx);

// func_800075DC: the mod replaced it; taken over WHOLE by native::rom_unpack_moveset_slots (exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp: our own copy of its converted text, changed) -- Native C++ unpack_moveset_slots (func_800075DC). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800075DC(recomp_context* ctx);

// func_80009594: the mod replaced it; taken over WHOLE by native::rom_number_unit_suffix (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ number_unit_suffix (func_80009594). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80009594(recomp_context* ctx);

// func_8000A470: the mod replaced it; taken over WHOLE by native::nameplate_font (exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp: our own copy of its converted text, changed) -- the entrances' nameplate font: our own copy, the font from the arena's own table. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8000A470(recomp_context* ctx, s32 arg0);

// func_8000A6DC: the mod replaced it; taken over WHOLE by native::roster_page_of_fwd (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Superstar Select forward page/box lookup over expanded page table natively (replaces RECOMP_PATCH func_8000A6DC). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_8000A6DC(s32 arg0);

// func_8000A758: the mod replaced it; taken over WHOLE by native::roster_page_of_back (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Superstar Select backward page/box lookup over expanded page table natively (replaces RECOMP_PATCH func_8000A758). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_8000A758(s32 arg0);

// func_8000A7D8: the mod replaced it; taken over WHOLE by native::roster_page_box (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Superstar Select page box entry pointer lookup over expanded page table natively (replaces RECOMP_PATCH func_8000A7D8). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_8000A7D8(u32 arg0, s32 arg1);

// func_8000AAF4: the mod replaced it; taken over WHOLE by native::media_entrance_song (exe/WWFNoMercyRecomp/src/main/native/native_media.cpp: our own copy of its converted text, changed) -- Superstar entrance song resolver across user, folder, extended slot, and native folder themes natively (replaces RECOMP_PATCH func_8000AAF4). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_8000AAF4(recomp_context* ctx, s32 arg0, s32 arg1);

// func_8000AB64: the mod replaced it; taken over WHOLE by native::media_entrance_fx (exe/WWFNoMercyRecomp/src/main/native/native_media.cpp: our own copy of its converted text, changed) -- Superstar entrance effects resolver with Revenge/WM2000 white-stage lighting rule natively (replaces RECOMP_PATCH func_8000AB64). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_8000AB64(recomp_context* ctx, s32 arg0, s32 arg1);

// func_8000AB9C: the mod replaced it; taken over WHOLE by native::roster_photo_unsigned (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Superstar photo number read unsigned 0..255 natively (replaces mod/gen/patches.py func_8000AB9C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_8000AB9C(recomp_context* ctx, s32 arg0, s32 arg1);

// func_8000AE38: the mod replaced it; taken over WHOLE by native::roster_ord_to_id (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- map roster ordinal to Superstar ID across stock, CAW, built-in extra, and folder wrestlers natively (replaces RECOMP_PATCH func_8000AE38). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: u32 func_8000AE38(s32 arg0);

// func_8000AE78: the mod replaced it; taken over WHOLE by native::roster_id_to_ord (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Superstar ID-to-ordinal lookup with staging-seat allocation migrated natively from mod/src/roster.c (replaces RECOMP_PATCH func_8000AE78). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_8000AE78(recomp_context* ctx, s32 arg0);

// func_8000B004: the mod replaced it; taken over WHOLE by native::roster_build_pages_native (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Superstar Select default page builder invoked natively via arcade_on_share bridge (replaces RECOMP_PATCH func_8000B004). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8000B004(recomp_context* ctx);

// func_8000B4B8: the mod replaced it; taken over WHOLE by native::roster_record (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- costume record pointer getter across stock, CAW, built-in extra, and folder wrestlers natively (replaces RECOMP_PATCH func_8000B4B8). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_8000B4B8(s32 arg0, s32 arg1);

// func_8000B560: the mod replaced it; taken over WHOLE by native::roster_moves (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- moveset pointer getter across stock, CAW, built-in extra, and folder wrestlers natively (replaces RECOMP_PATCH func_8000B560). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_8000B560(s32 arg0);

// func_8000B834: the mod replaced it; taken over WHOLE by native::roster_build_record (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- build Superstar costume record across ROM, extended ports, folder wrestlers, and stock folder overrides natively (replaces RECOMP_PATCH func_8000B834). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8000B834(recomp_context* ctx, s32 arg0, s32 arg1, s32 arg2);

// func_8000B914: the mod replaced it; taken over WHOLE by native::roster_load_moves (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- load Superstar moveset across ROM, extended ports, folder wrestlers, stock folders, and removed-man relation clearing natively (replaces RECOMP_PATCH func_8000B914). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8000B914(recomp_context* ctx, s32 arg0, s32 arg1);

// func_8000B9B0: the mod replaced it; taken over WHOLE by native::roster_build_all (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- build entire Superstar roster from ROM, extended ports, folder wrestlers, stock folders, and rivals natively (replaces RECOMP_PATCH func_8000B9B0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8000B9B0(recomp_context* ctx);

// func_8000F3B0: the mod replaced it; taken over WHOLE by native::rom_draw_picture_tiled (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ draw_picture_tiled (func_8000F3B0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8000F3B0(recomp_context* ctx);

// func_80011340: the mod replaced it; taken over WHOLE by native::movex_anim_stream (exe/WWFNoMercyRecomp/src/main/native/native_movex.cpp: our own copy of its converted text, changed) -- animation chunk streamer for ROM, wmport pack, and folder animations natively (replaces RECOMP_PATCH func_80011340). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80011340(recomp_context* ctx, s32 arg0, s32 arg1);

// func_80011A54: the mod replaced it; taken over WHOLE by native::movex_anim_frames (exe/WWFNoMercyRecomp/src/main/native/native_movex.cpp: our own copy of its converted text, changed) -- animation frame count reader for stock and library/folder animations natively (replaces RECOMP_PATCH func_80011A54). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_80011A54(s32 arg0);

// func_80011A78: the mod replaced it; taken over WHOLE by native::movex_anim_speed (exe/WWFNoMercyRecomp/src/main/native/native_movex.cpp: our own copy of its converted text, changed) -- animation playback speed reader for stock and library/folder animations natively (replaces RECOMP_PATCH func_80011A78). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: f32 func_80011A78(s32 arg0);

// func_80011AC0: the mod replaced it; taken over WHOLE by native::movex_anim_endpose (exe/WWFNoMercyRecomp/src/main/native/native_movex.cpp: our own copy of its converted text, changed) -- animation end pose reader for stock and library/folder animations natively (replaces RECOMP_PATCH func_80011AC0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: u32 func_80011AC0(s32 arg0);

// func_80011AE8: the mod replaced it; taken over WHOLE by native::movex_anim_pose_now (exe/WWFNoMercyRecomp/src/main/native/native_movex.cpp: our own copy of its converted text, changed) -- active animation player current pose reader natively (replaces RECOMP_PATCH func_80011AE8). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: u32 func_80011AE8(s32 arg0);

// func_80011BD8: the mod replaced it; taken over WHOLE by native::movex_anim_details (exe/WWFNoMercyRecomp/src/main/native/native_movex.cpp: our own copy of its converted text, changed) -- animation details unpacker with floor end-level guard natively (replaces RECOMP_PATCH func_80011BD8). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80011BD8(recomp_context* ctx, P<void> arg0, s32 arg1);

// func_80011D30: the mod replaced it; taken over WHOLE by native::movex_anim_recpart (exe/WWFNoMercyRecomp/src/main/native/native_movex.cpp: our own copy of its converted text, changed) -- animation record sound/event tail lookup natively (replaces RECOMP_PATCH func_80011D30). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_80011D30(s32 arg0);

// func_80012130: the mod replaced it; taken over WHOLE by native::bones_anim_drive (exe/WWFNoMercyRecomp/src/main/native/native_bones.cpp: our own copy of its converted text, changed) -- per-frame wrestler animation driver routed natively without MIPS trampoline (replaces RECOMP_PATCH func_80012130). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80012130(recomp_context* ctx, u32 arg0, s32 arg1, u32 arg2, P<void> arg3, P<void> arg4, u8 arg5, s32 arg6, s32 arg7);

// func_80012BE0: the mod replaced it; taken over WHOLE by native::bones_build_skeleton (exe/WWFNoMercyRecomp/src/main/native/native_bones.cpp: our own copy of its converted text, changed) -- per-frame 19-bone wrestler skeleton builder routed natively without MIPS trampoline (replaces RECOMP_PATCH func_80012BE0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80012BE0(recomp_context* ctx, s32 arg0);

// func_80012F48: the mod replaced it; taken over WHOLE by native::bones_anim_settle (exe/WWFNoMercyRecomp/src/main/native/native_bones.cpp: our own copy of its converted text, changed) -- move-start bone settling routed natively without MIPS trampoline (replaces RECOMP_PATCH func_80012F48). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80012F48(recomp_context* ctx, s32 arg0, s32 arg1, s32 arg2);

// func_80013234: the mod replaced it; taken over WHOLE by native::bones_anim_step (exe/WWFNoMercyRecomp/src/main/native/native_bones.cpp: our own copy of its converted text, changed) -- per-frame animation keyframe step routed natively without MIPS trampoline (replaces RECOMP_PATCH func_80013234). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80013234(recomp_context* ctx, s32 arg0);

// func_800132D8: the mod replaced it; taken over WHOLE by native::bones_anim_blend (exe/WWFNoMercyRecomp/src/main/native/native_bones.cpp: our own copy of its converted text, changed) -- per-frame animation keyframe blend routed natively without MIPS trampoline (replaces RECOMP_PATCH func_800132D8). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800132D8(recomp_context* ctx, s32 arg0, s32 arg1);

// func_80014494: the mod replaced it; taken over WHOLE by native::ringstage_place_shadow (exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp: our own copy of its converted text, changed) -- a man's shadow: our own copy, on the ramp and the stage the ground he's lifted by. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80014494(recomp_context* ctx, s32 arg0, s32 arg1, s32 arg2);

// func_80014E44: the mod replaced it; taken over WHOLE by native::skel_show (exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp: our own copy of its converted text, changed) -- whole-model visibility for menus and shadows natively (replaces RECOMP_PATCH func_80014E44). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80014E44(s32 arg0, s32 arg1);

// func_80014F5C: the mod replaced it; taken over WHOLE by native::skel_visible (exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp: our own copy of its converted text, changed) -- per-frame bone visibility culling and split-part flags natively (replaces RECOMP_PATCH func_80014F5C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80014F5C(recomp_context* ctx, s32 arg0);

// func_80015D8C: the mod replaced it; taken over WHOLE by native::skel_setup (exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp: our own copy of its converted text, changed) -- wrestler 28-bone skeleton builder for No Mercy and WM2000/Revenge models natively (replaces RECOMP_PATCH func_80015D8C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80015D8C(recomp_context* ctx, P<void> arg0, u32 arg1);

// func_80016464: the mod replaced it; taken over WHOLE by native::skel_textures (exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp: our own copy of its converted text, changed) -- two-phase part texture loader and folder model lease release natively (replaces RECOMP_PATCH func_80016464). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80016464(recomp_context* ctx, P<void> arg0, s32 arg1, s32 arg2);

// func_80016D2C: the mod replaced it; taken over WHOLE by native::hands_frame (exe/WWFNoMercyRecomp/src/main/native/native_hands.cpp: our own copy of its converted text, changed) -- per-frame hand pose updater for No Mercy and WM2000/Revenge models natively (replaces RECOMP_PATCH func_80016D2C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80016D2C(recomp_context* ctx);

// func_80017C64: the mod replaced it; taken over WHOLE by native::media_play_song (exe/WWFNoMercyRecomp/src/main/native/native_media.cpp: our own copy of its converted text, changed) -- song player uses expanded media_songs table and SONGS_N + 64 count natively (replaces mod/gen/patches.py func_80017C64). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80017C64(recomp_context* ctx, s32 arg0, s32 arg1, s32 arg2);

// func_80018258: the mod replaced it; taken over WHOLE by native::six_fwd_80018258 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man entry forwarder calling rw_80018258 natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80018258(recomp_context* ctx);

// func_8001858C: the mod replaced it; taken over WHOLE by native::parts_param_colours (exe/WWFNoMercyRecomp/src/main/native/native_parts.cpp: our own copy of its converted text, changed) -- body part param colour resolver uses expanded parts_param_kind and parts_param_files tables natively (replaces mod/gen/patches.py func_8001858C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8001858C(P<void> arg0, s32 arg1, s32 arg2, s32 arg3);

// func_80018A3C: the mod replaced it; taken over WHOLE by native::parts_build_model (exe/WWFNoMercyRecomp/src/main/native/native_parts.cpp: our own copy of its converted text, changed) -- costume-to-model builder over expanded parts tables and parts_model_post natively (replaces mod/gen/patches.py func_80018A3C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80018A3C(recomp_context* ctx, s32 arg0, P<void> arg1);

// func_800199CC: the mod replaced it; taken over WHOLE by native::skel_pal_group_a (exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp: our own copy of its converted text, changed) -- palette group loader guarded by heap palette room check natively (replaces mod/gen/patches.py func_800199CC). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800199CC(recomp_context* ctx, s32 arg0, P<s16> arg1, P<u8> arg2, s32 arg3, s32 arg4);

// func_80019B38: the mod replaced it; taken over WHOLE by native::skel_pal_group_b (exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp: our own copy of its converted text, changed) -- palette group loader guarded by heap palette room check natively (replaces mod/gen/patches.py func_80019B38). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80019B38(recomp_context* ctx, s32 arg0, P<s16> arg1, P<s8> arg2, s32 arg3);

// func_80019C54: the mod replaced it; taken over WHOLE by native::skel_pal_group_c (exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp: our own copy of its converted text, changed) -- palette group loader guarded by heap palette room check natively (replaces mod/gen/patches.py func_80019C54). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80019C54(recomp_context* ctx, s32 arg0, P<s16> arg1, P<s8> arg2, s32 arg3);

// func_80019D88: the mod replaced it; taken over WHOLE by native::skel_build_face_textures (exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp: our own copy of its converted text, changed) -- face and skin palette group builder guarded by heap palette room check natively (replaces mod/gen/patches.py func_80019D88). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80019D88(recomp_context* ctx, s32 arg0, P<void> arg1);

// func_8001AC44: the mod replaced it; taken over WHOLE by native::parts_unpack (exe/WWFNoMercyRecomp/src/main/native/native_parts.cpp: our own copy of its converted text, changed) -- costume looks unpacker for stock, folder, builtin, and extended keys natively (replaces RECOMP_PATCH func_8001AC44). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8001AC44(recomp_context* ctx, s32 arg0, P<void> arg1);

// func_8001D8EC: the mod replaced it; taken over WHOLE by native::stage_set_build (exe/WWFNoMercyRecomp/src/main/native/native_arena_build.cpp: our own copy of its converted text, changed) -- the stage set built: our own copy, the arena's set as the mod had it (its lists, count, z, parts), or an arena's own set piece. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8001D8EC(recomp_context* ctx);

// func_8001DA24: the mod replaced it; taken over WHOLE by native::stage_set_free (exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp: our own copy of its converted text, changed) -- the stage set freed: our own copy, the arena's parts array and the count built. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8001DA24(recomp_context* ctx);

// func_8001DA6C: the mod replaced it; taken over WHOLE by native::stage_set_rebuild (exe/WWFNoMercyRecomp/src/main/native/native_arena_build.cpp: our own copy of its converted text, changed) -- the stage set made again in place: our own copy, as stage_set_build. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8001DA6C(recomp_context* ctx, s32 arg0);

// func_8001DB4C: the mod replaced it; taken over WHOLE by native::table_setup (exe/WWFNoMercyRecomp/src/main/native/native_announce.cpp: our own copy of its converted text, changed) -- the announce table set up with the arena (our own copy: the game's no-table test true for an arena without one), then JR and King made for the scene. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8001DB4C(recomp_context* ctx);

// func_8001DF38: the mod replaced it; taken over WHOLE by native::table_frame (exe/WWFNoMercyRecomp/src/main/native/native_announce.cpp: our own copy of its converted text, changed) -- the announce table every frame (our own copy, the same way), then JR and King: their pose, their look, their draw order against the table. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8001DF38(recomp_context* ctx);

// func_8001E488: the mod replaced it; taken over WHOLE by native::table_again (exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp: our own copy of its converted text, changed) -- the announce table put right for the ring made again: our own copy, the game's no-table test true for an arena without one. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8001E488(recomp_context* ctx);

// func_8001F2D8: the mod replaced it; taken over WHOLE by native::close_scene_build (exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp: our own copy of its converted text, changed) -- the entrances' close scene built: our own copy, its tables the arena's (each literal placed by the address it reads). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8001F2D8(recomp_context* ctx, s32 arg0, s32 arg1, P<void> arg2);

// func_8001FFA8: the mod replaced it; taken over WHOLE by native::close_scene_frame (exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp: our own copy of its converted text, changed) -- the close scene's per-frame work: our own copy, its tables the arena's (each literal placed by the address it reads). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8001FFA8(recomp_context* ctx);

// func_80020B58: the mod replaced it; taken over WHOLE by native::close_scene_rebuild (exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp: our own copy of its converted text, changed) -- the close scene built over one already built: our own copy, its tables the arena's (each literal placed by the address it reads). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80020B58(recomp_context* ctx, u32 arg0, s32 arg1, P<void> arg2);

// func_80021980: the mod replaced it; taken over WHOLE by native::ring_side_rope_points (exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp: our own copy of its converted text, changed) -- a ring side's rope points: our own copy, the ropes' colour sets the arena's (each literal placed by the address it reads). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80021980(recomp_context* ctx, P<void> arg0, s32 arg1);

// func_80022178: the mod replaced it; taken over WHOLE by native::rom_pull_ropes_to_holders (exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp: our own copy of its converted text, changed) -- Native C++ pull_ropes_to_holders (func_80022178). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80022178(recomp_context* ctx);

// func_80026F60: the mod replaced it; taken over WHOLE by native::rom_init_sound_driver (exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp: our own copy of its converted text, changed) -- Native C++ init_sound_driver (func_80026F60). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80026F60(recomp_context* ctx);

// func_800295AC: the mod replaced it; taken over WHOLE by native::rom_find_channel_for_track (exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp: our own copy of its converted text, changed) -- Native C++ find_channel_for_track (func_800295AC). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800295AC(recomp_context* ctx);

// func_8002B0C0: the mod replaced it; taken over WHOLE by native::themes_audio_dma (exe/WWFNoMercyRecomp/src/main/native/native_audio_dma.cpp: our own copy of its converted text, changed) -- libultra audio DMA callback for ROM, content pack, folder theme packs, and silent stream natively (replaces RECOMP_PATCH func_8002B0C0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8002B0C0(recomp_context* ctx, s32 arg0, s32 arg1);

// func_8002B5B8: the mod replaced it; taken over WHOLE by native::rom_audio_manager_thread (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ audio synthesis & AI buffer submission thread. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8002B5B8(recomp_context* ctx);

// func_80034310: the mod replaced it; taken over WHOLE by native::rom_os_inval_dcache (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra osInvalDCache stub. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80034310(recomp_context* ctx);

// func_800343C0: the mod replaced it; taken over WHOLE by native::rom_os_inval_icache (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra osInvalICache stub. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800343C0(recomp_context* ctx);

// func_80034440: the mod replaced it; taken over WHOLE by native::rom_os_writeback_dcache (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra osWritebackDCache stub. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80034440(recomp_context* ctx);

// func_800344C0: the mod replaced it; taken over WHOLE by native::rom_os_writeback_dcache_all (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra osWritebackDCacheAll stub. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800344C0(recomp_context* ctx);

// func_800344F0: the mod replaced it; taken over WHOLE by native::input_cont_start_read (exe/WWFNoMercyRecomp/src/main/native/native_input.cpp: our own copy of its converted text, changed) -- osContStartReadData routed natively to PC input (replaces RECOMP_PATCH func_800344F0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_800344F0(recomp_context* ctx, s32 arg0);

// func_80034570: the mod replaced it; taken over WHOLE by native::input_cont_get_query (exe/WWFNoMercyRecomp/src/main/native/native_input.cpp: our own copy of its converted text, changed) -- osContGetQuery routed natively to PC controller status (replaces RECOMP_PATCH func_80034570). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80034570(recomp_context* ctx, s32 arg0);

// func_80034590: the mod replaced it; taken over WHOLE by native::input_cont_start_query (exe/WWFNoMercyRecomp/src/main/native/native_input.cpp: our own copy of its converted text, changed) -- osContStartQuery routed natively to PC input (replaces RECOMP_PATCH func_80034590). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_80034590(recomp_context* ctx, s32 arg0);

// func_80034618: the mod replaced it; taken over WHOLE by native::input_cont_get_read (exe/WWFNoMercyRecomp/src/main/native/native_input.cpp: our own copy of its converted text, changed) -- osContGetReadData calling arcade_cont_read and per-frame mod heap/roster/pad services natively (replaces RECOMP_PATCH func_80034618). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80034618(recomp_context* ctx, P<u16> arg0);

// func_80034B50: the mod replaced it; taken over WHOLE by native::rom_gu_align_f (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ gu_align_f (func_80034B50). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80034B50(recomp_context* ctx);

// func_80034D1C: the mod replaced it; taken over WHOLE by native::rom_gu_rotate_f (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ gu_rotate_f (func_80034D1C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80034D1C(recomp_context* ctx);

// func_80035040: the mod replaced it; taken over WHOLE by native::rom_gu_look_at_f (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ gu_look_at_f (func_80035040). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80035040(recomp_context* ctx);

// func_800353C0: the mod replaced it; taken over WHOLE by native::rom_gu_look_at (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ gu_look_at (func_800353C0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800353C0(recomp_context* ctx);

// func_80037D70: the mod replaced it; taken over WHOLE by native::rom_os_stub_80037D70 (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra 0-instruction OS stub. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80037D70(recomp_context* ctx);

// func_80038050: the mod replaced it; taken over WHOLE by native::rom_vi_manager_thread (exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp: our own copy of its converted text, changed) -- Native C++ vi_manager_thread (func_80038050). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80038050(recomp_context* ctx);

// func_80039890: the mod replaced it; taken over WHOLE by native::input_motor_control (exe/WWFNoMercyRecomp/src/main/native/native_input.cpp: our own copy of its converted text, changed) -- osMotorStart/Stop rumble routed natively to PC input (replaces RECOMP_PATCH func_80039890). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_80039890(recomp_context* ctx, P<void> arg0, s32 arg1);

// func_800399D4: the mod replaced it; taken over WHOLE by native::input_motor_init (exe/WWFNoMercyRecomp/src/main/native/native_input.cpp: our own copy of its converted text, changed) -- osMotorInit OSPfs initialization handled natively (replaces RECOMP_PATCH func_800399D4). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_800399D4(recomp_context* ctx, s32 arg0, P<void> arg1, s32 arg2);

// func_8003A270: the mod replaced it; taken over WHOLE by native::rom_pfs_read_write_file (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra osPfsReadWriteFile. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8003A270(recomp_context* ctx);

// func_8003B230: the mod replaced it; taken over WHOLE by native::rom_pfs_get_status (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra __osPfsGetStatus. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8003B230(recomp_context* ctx);

// func_8003C760: the mod replaced it; taken over WHOLE by native::rom_os_stub_8003C760 (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra 0-instruction OS stub. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8003C760(recomp_context* ctx);

// func_8003CCA4: the mod replaced it; taken over WHOLE by native::rom_os_stub_8003CCA4 (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra 0-instruction OS stub. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8003CCA4(recomp_context* ctx);

// func_8003CCBC: the mod replaced it; taken over WHOLE by native::rom_os_stub_8003CCBC (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra 0-instruction OS stub. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8003CCBC(recomp_context* ctx);

// func_8003CCEC: the mod replaced it; taken over WHOLE by native::rom_os_dispatch_event (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra __osDispatchEvent helper. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8003CCEC(recomp_context* ctx);

// func_8003CDDC: the mod replaced it; taken over WHOLE by native::rom_os_enqueue_and_yield (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra __osEnqueueAndYield stub. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8003CDDC(recomp_context* ctx);

// func_8003CF44: the mod replaced it; taken over WHOLE by native::rom_os_stub_8003CF44 (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra 0-instruction OS stub. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8003CF44(recomp_context* ctx);

// func_8003E260: the mod replaced it; taken over WHOLE by native::rom_os_stub_8003E260 (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra 0-instruction OS stub. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8003E260(recomp_context* ctx);

// func_8003E280: the mod replaced it; taken over WHOLE by native::rom_os_stub_8003E280 (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra 0-instruction OS stub. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8003E280(recomp_context* ctx);

// func_8003E290: the mod replaced it; taken over WHOLE by native::rom_os_set_compare (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra __osSetCompare stub. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8003E290(recomp_context* ctx);

// func_8003E2A0: the mod replaced it; taken over WHOLE by native::rom_os_set_fpc_csr (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra __osSetFpcCsr. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8003E2A0(recomp_context* ctx);

// func_8003E2B0: the mod replaced it; taken over WHOLE by native::rom_os_stub_8003E2B0 (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra 0-instruction OS stub. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8003E2B0(recomp_context* ctx);

// func_8003E2C0: the mod replaced it; taken over WHOLE by native::rom_os_stub_8003E2C0 (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra 0-instruction OS stub. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8003E2C0(recomp_context* ctx);

// func_8003E550: the mod replaced it; taken over WHOLE by native::rom_os_stub_8003E550 (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra 0-instruction OS stub. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8003E550(recomp_context* ctx);

// func_8003E5B0: the mod replaced it; taken over WHOLE by native::rom_os_stub_8003E5B0 (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra 0-instruction OS stub. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8003E5B0(recomp_context* ctx);

// func_8003EF00: the mod replaced it; taken over WHOLE by native::rom_printf_integer_to_text (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ libultra _Litob integer formatter. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8003EF00(recomp_context* ctx);

// func_8003FEF4: the mod replaced it; taken over WHOLE by native::rom_ull_div_u32 (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ unsigned 64-by-32 division helper. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8003FEF4(recomp_context* ctx);

// func_8003FFC0: the mod replaced it; taken over WHOLE by native::rom_signed_divide_64 (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ signed 64-bit integer division. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8003FFC0(recomp_context* ctx);

// func_80040130: the mod replaced it; taken over WHOLE by native::rom_unsigned_divide_64 (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ unsigned 64-bit integer division. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80040130(recomp_context* ctx);

// func_80040150: the mod replaced it; taken over WHOLE by native::rom_unsigned_mod_64 (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ unsigned 64-bit integer modulo. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80040150(recomp_context* ctx);

// func_800DA494: the mod replaced it; taken over WHOLE by native::rom_read_microsecond_clock (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ microsecond clock reader. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800DA494(recomp_context* ctx);

// func_800DB9E8: the mod replaced it; taken over WHOLE by native::rom_draw_image_in_tiles_scaled (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ draw_image_in_tiles_scaled (func_800DB9E8). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800DB9E8(recomp_context* ctx);

// func_800DBA88: the mod replaced it; taken over WHOLE by native::media_winner_song (exe/WWFNoMercyRecomp/src/main/native/native_media.cpp: our own copy of its converted text, changed) -- match winner theme resolution for up to 32 slots migrated natively from mod/src/media.c (replaces RECOMP_PATCH func_800DBA88). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800DBA88(recomp_context* ctx);

// func_800DCD28: the mod replaced it; taken over WHOLE by native::rom_draw_text_texture_stretched (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ draw_text_texture_stretched (func_800DCD28). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800DCD28(recomp_context* ctx);

// func_800DD5F4: the mod replaced it; taken over WHOLE by native::rom_draw_count_out_digit (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ draw_count_out_digit (func_800DD5F4). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800DD5F4(recomp_context* ctx);

// func_800DD740: the mod replaced it; taken over WHOLE by native::story_card_text (exe/WWFNoMercyRecomp/src/main/native/native_story.cpp: our own copy of its converted text, changed) -- Story Mode match card, menu label, Lumberjack/Survivor captions, and custom story string lookup natively (replaces RECOMP_PATCH func_800DD740). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_800DD740(recomp_context* ctx, s32 arg0);

// func_800DDCE8: the mod replaced it; taken over WHOLE by native::rom_format_price (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ format_price (func_800DDCE8). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800DDCE8(recomp_context* ctx);

// func_800DF2C8: the mod replaced it; taken over WHOLE by native::files_sprite_cache_slot (exe/WWFNoMercyRecomp/src/main/native/native_files.cpp: our own copy of its converted text, changed) -- sprite cache file ID check widened to 0x7FFF natively (replaces mod/gen/patches.py func_800DF2C8). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_800DF2C8(recomp_context* ctx, u32 arg0);

// func_800DFED0: the mod replaced it; taken over WHOLE by native::six_fwd_800DFED0 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man entry forwarder calling rw_800DFED0 natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800DFED0(recomp_context* ctx);

// func_800E0D20: the mod replaced it; taken over WHOLE by native::six_fwd_800E0D20 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man entry forwarder calling rw_800E0D20 natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800E0D20(recomp_context* ctx);

// func_800E12F8: the mod replaced it; taken over WHOLE by native::rom_note_match_end_reason (exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp: our own copy of its converted text, changed) -- Native C++ note_match_end_reason (func_800E12F8). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800E12F8(recomp_context* ctx);

// func_800E1E60: the mod replaced it; taken over WHOLE by native::ringstage_match_frame (exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp: our own copy of its converted text, changed) -- the frame's men: our own copy, the camera blended into the stage area's up the ramp, the shadow's height his lift. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800E1E60(recomp_context* ctx, s32 arg0);

// func_800E22D8: the mod replaced it; taken over WHOLE by native::media_entrant_song (exe/WWFNoMercyRecomp/src/main/native/native_media.cpp: our own copy of its converted text, changed) -- Royal Rumble run-in entrant song resolver supporting extended and folder themes natively (replaces RECOMP_PATCH func_800E22D8). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_800E22D8(recomp_context* ctx, s32 arg0, s32 arg1);

// func_800E2344: the mod replaced it; taken over WHOLE by native::rom_update_match_camera (exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp: our own copy of its converted text, changed) -- Native C++ update_match_camera (func_800E2344). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800E2344(recomp_context* ctx);

// func_800E284C: the mod replaced it; taken over WHOLE by native::rom_wrap_radians (exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp: our own copy of its converted text, changed) -- Native C++ wrap_radians (func_800E284C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800E284C(recomp_context* ctx);

// func_800E3020: the mod replaced it; taken over WHOLE by native::roster_pages_to_save (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- serialize stock 12 Superstar Select pages into save image restoring removed boxes and Benoit slot natively (replaces RECOMP_PATCH func_800E3020). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800E3020(recomp_context* ctx);

// func_800E30DC: the mod replaced it; taken over WHOLE by native::roster_pages_from_save_native (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Superstar Select save-image page loader invoked natively via arcade_on_share bridge (replaces RECOMP_PATCH func_800E30DC). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800E30DC(recomp_context* ctx);

// func_800E31C4: the mod replaced it; taken over WHOLE by native::roster_save_one (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- pack and save one stock/CAW Superstar into save image leaving added Superstars out natively (replaces RECOMP_PATCH func_800E31C4). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800E31C4(recomp_context* ctx, s32 arg0);

// func_800E3330: the mod replaced it; taken over WHOLE by native::roster_pack_one (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- pack one stock/CAW Superstar into save image without writing leaving added Superstars out natively (replaces RECOMP_PATCH func_800E3330). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800E3330(recomp_context* ctx, s32 arg0);

// func_800E4450: the mod replaced it; taken over WHOLE by native::roster_stats_alloc (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- expanded per-ordinal menu stats table allocator and initializer natively (replaces RECOMP_PATCH func_800E4450). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800E4450(recomp_context* ctx);

// func_800E5A44: the mod replaced it; taken over WHOLE by native::roster_copy_saved (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- copy edit slot 83 saved data onto stock/CAW Superstar and save natively (replaces RECOMP_PATCH func_800E5A44). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800E5A44(recomp_context* ctx, s32 arg0);

// func_800EBD2C: the mod replaced it; taken over WHOLE by native::rom_fill_contact_list (exe/WWFNoMercyRecomp/src/main/native/native_rom_final.cpp: our own copy of its converted text, changed) -- Native C++ fill_contact_list (match wrestler & prop contact list builder and sorter). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800EBD2C(recomp_context* ctx);

// func_800EC484: the mod replaced it; taken over WHOLE by native::teams_retarget (exe/WWFNoMercyRecomp/src/main/native/native_teams.cpp: our own copy of its converted text, changed) -- target switch filtering teammates and eliminated slots migrated natively from mod/src/teams.c (replaces RECOMP_PATCH func_800EC484). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800EC484(recomp_context* ctx);

// func_800EC698: the mod replaced it; taken over WHOLE by native::gameplay_wrestler_set_move (exe/WWFNoMercyRecomp/src/main/native/native_gameplay.cpp: our own copy of its converted text, changed) -- wrestler moveset entry start routing through qa_move_entry and movex_chain_pick natively (replaces mod/gen/patches.py func_800EC698). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800EC698(recomp_context* ctx, s32 arg0, s32 arg1, s32 arg2);

// func_800EC940: the mod replaced it; taken over WHOLE by native::six_fwd_800EC940 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man entry forwarder calling rw_800EC940 natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800EC940(recomp_context* ctx);

// func_800EC990: the mod replaced it; taken over WHOLE by native::six_fwd_800EC990 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man entry forwarder calling rw_800EC990 natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800EC990(recomp_context* ctx);

// func_800ECA54: the mod replaced it; taken over WHOLE by native::rom_measure_move_reach_step (exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp: our own copy of its converted text, changed) -- Native C++ measure_move_reach_step (func_800ECA54). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800ECA54(recomp_context* ctx);

// func_800ECCF4: the mod replaced it; taken over WHOLE by native::rom_story_championship_percent_seen (exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp: our own copy of its converted text, changed) -- Native C++ story_championship_percent_seen (func_800ECCF4). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800ECCF4(recomp_context* ctx);

// func_800ECDCC: the mod replaced it; taken over WHOLE by native::rom_story_node_chapter (exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp: our own copy of its converted text, changed) -- Native C++ story_node_chapter (func_800ECDCC). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800ECDCC(recomp_context* ctx);

// func_800ED130: the mod replaced it; taken over WHOLE by native::story_set_node (exe/WWFNoMercyRecomp/src/main/native/native_story.cpp: our own copy of its converted text, changed) -- Story Mode node setup, custom story cast init, removed-wrestler stand-ins, and slot resolution migrated natively from mod/src/story.c (replaces RECOMP_PATCH func_800ED130). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800ED130(recomp_context* ctx, s32 arg0);

// func_800EDCF4: the mod replaced it; taken over WHOLE by native::six_fwd_800EDCF4 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man entry forwarder calling rw_800EDCF4 natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800EDCF4(recomp_context* ctx);

// func_800EDE48: the mod replaced it; taken over WHOLE by native::six_fwd_800EDE48 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man entry forwarder calling rw_800EDE48 natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800EDE48(recomp_context* ctx);

// func_800EE130: the mod replaced it; taken over WHOLE by native::six_fwd_800EE130 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man entry forwarder calling rw_800EE130 natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800EE130(recomp_context* ctx);

// func_800EE1F0: the mod replaced it; taken over WHOLE by native::story_branch (exe/WWFNoMercyRecomp/src/main/native/native_story.cpp: our own copy of its converted text, changed) -- Story Mode post-match branch evaluation, custom story conditions/sets, and retry logic migrated natively from mod/src/story.c (replaces RECOMP_PATCH func_800EE1F0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800EE1F0(recomp_context* ctx);

// func_800EE3EC: the mod replaced it; taken over WHOLE by native::bigshow_story_rumble (exe/WWFNoMercyRecomp/src/main/native/native_bigshow.cpp: our own copy of its converted text, changed) -- Story Mode Royal Rumble entrant setup with Big Show and removed-Superstar stand-ins natively (replaces RECOMP_PATCH func_800EE3EC). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: u32 func_800EE3EC(recomp_context* ctx, s32 arg0);

// func_800F03F0: the mod replaced it; taken over WHOLE by native::ringstage_cpu_step (exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp: our own copy of its converted text, changed) -- CPU wrestler step calling ringstage AI think/after and mod CPU pre/post callbacks natively (replaces hooks_recomp.c + patches.py func_800F03F0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800F03F0(recomp_context* ctx, s32 arg0);

// func_800F0748: the mod replaced it; taken over WHOLE by native::rom_draw_picture_script (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ draw_picture_script (func_800F0748). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800F0748(recomp_context* ctx);

// func_800F6154: the mod replaced it; taken over WHOLE by native::ringstage_ai_back_to_ring (exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp: our own copy of its converted text, changed) -- the CPU's back-to-the-ring: our own copy, not with his man up the aisle. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_800F6154(recomp_context* ctx);

// func_800F8F48: the mod replaced it; taken over WHOLE by native::rom_ai_choose_attack_kind_at_lying_target (exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp: our own copy of its converted text, changed) -- Native C++ ai_choose_attack_kind_at_lying_target (func_800F8F48). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_800F8F48(recomp_context* ctx);

// func_80107AD0: the mod replaced it; taken over WHOLE by native::rom_draw_text_picture_fitted (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ draw_text_picture_fitted (func_80107AD0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80107AD0(recomp_context* ctx);

// func_8010958C: the mod replaced it; taken over WHOLE by native::roster_select_step_page (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Superstar Select L/R page stepping across all roster_pages_n pages natively (replaces mod/gen/patches.py func_8010958C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_8010958C(recomp_context* ctx, s32 arg0);

// func_80109954: the mod replaced it; taken over WHOLE by native::photos_caw_main_preview (exe/WWFNoMercyRecomp/src/main/native/native_photos.cpp: our own copy of its converted text, changed) -- CAW main preview resolves extended photo range and CI4/TLUT files natively (replaces mod/gen/patches.py func_80109954). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80109954(recomp_context* ctx, P<void> arg0);

// func_80109F88: the mod replaced it; taken over WHOLE by native::pick_entrance_step (exe/WWFNoMercyRecomp/src/main/native/native_entrance.cpp: our own copy of its converted text, changed) -- the entrance's next step picked and set up: our own copy, the video step's test answered through FULL SCREEN TITANTRONS, the close shot's byte from the arena's own table; the close shot in the full arena where it has a stage. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80109F88(recomp_context* ctx, s32 arg0, s32 arg1);

// func_8010A084: the mod replaced it; taken over WHOLE by native::rom_ai_pick_taunt_stick_direction (exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp: our own copy of its converted text, changed) -- Native C++ ai_pick_taunt_stick_direction (func_8010A084). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8010A084(recomp_context* ctx);

// func_8010A9E8: the mod replaced it; taken over WHOLE by native::roster_select_random (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Superstar Select Random over roster_pages_n, roster_random_ord, and variant_random_pick natively (replaces mod/gen/patches.py func_8010A9E8). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_8010A9E8(recomp_context* ctx);

// func_8010B66C: the mod replaced it; taken over WHOLE by native::roster_select_back (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Superstar Select back navigation reads roster_pages_tab natively (replaces mod/gen/patches.py func_8010B66C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8010B66C(recomp_context* ctx, P<void> arg0);

// func_8010BF54: the mod replaced it; taken over WHOLE by native::roster_select_move_cursor (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Superstar Select cursor movement and next-page wrap across all roster_pages_n pages natively (replaces mod/gen/patches.py func_8010BF54). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_8010BF54(recomp_context* ctx, P<void> arg0, s32 arg1);

// func_8010C998: the mod replaced it; taken over WHOLE by native::media_video_select (exe/WWFNoMercyRecomp/src/main/native/native_media.cpp: our own copy of its converted text, changed) -- entrance video selection and frame stepping for stock, port, and folder Titantrons migrated natively from mod/src/media.c (replaces RECOMP_PATCH func_8010C998). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_8010C998(recomp_context* ctx, s32 arg0);

// func_8010CC38: the mod replaced it; taken over WHOLE by native::story_scene_text (exe/WWFNoMercyRecomp/src/main/native/native_story.cpp: our own copy of its converted text, changed) -- Story Mode scene dialogue lookup with custom story variant and voice token expansion natively (replaces RECOMP_PATCH func_8010CC38). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_8010CC38(recomp_context* ctx, s32 arg0);

// func_8010D1E0: the mod replaced it; taken over WHOLE by native::story_scene_cond (exe/WWFNoMercyRecomp/src/main/native/native_story.cpp: our own copy of its converted text, changed) -- Story Mode scene op 0x7F conditions, variable sets, Titantron/announcer camera cuts migrated natively from mod/src/story.c (replaces RECOMP_PATCH func_8010D1E0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_8010D1E0(recomp_context* ctx, P<void> arg0);

// func_8010D44C: the mod replaced it; taken over WHOLE by native::rom_menu_back_action (exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp: our own copy of its converted text, changed) -- Native C++ menu_back_action (func_8010D44C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8010D44C(recomp_context* ctx);

// func_8010DAF8: the mod replaced it; taken over WHOLE by native::rom_do_menu_action (exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp: our own copy of its converted text, changed) -- Native C++ do_menu_action (func_8010DAF8). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8010DAF8(recomp_context* ctx);

// func_80110820: the mod replaced it; taken over WHOLE by native::files_ovlb_pic_load (exe/WWFNoMercyRecomp/src/main/native/native_files.cpp: our own copy of its converted text, changed) -- ovl_b picture file ID check widened to 0x7FFF natively (replaces mod/gen/patches.py func_80110820). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_80110820(recomp_context* ctx, s32 arg0);

// func_80110B30: the mod replaced it; taken over WHOLE by native::photos_edit_slot_preview (exe/WWFNoMercyRecomp/src/main/native/native_photos.cpp: our own copy of its converted text, changed) -- Edit slot preview resolves extended 100..255 photo CI4/TLUT files natively (replaces mod/gen/patches.py func_80110B30). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80110B30(recomp_context* ctx, P<void> arg0);

// func_80110D7C: the mod replaced it; taken over WHOLE by native::ringstage_running_wall_step (exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp: our own copy of its converted text, changed) -- a whipped man at a wall: our own copy, the door at the back of the stage opens only with someone else on the stage. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_80110D7C(recomp_context* ctx, P<void> arg0, s32 arg1);

// func_80110FD0_ovl_c: the mod replaced it; taken over WHOLE by native::roster_select_init_page (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Superstar Select initial page selection across all roster_pages_n pages natively (replaces mod/gen/patches.py func_80110FD0_ovl_c). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80110FD0_ovl_c(recomp_context* ctx, s32 arg0, s32 arg1);

// func_80111158: the mod replaced it; taken over WHOLE by native::menus_main_loop (exe/WWFNoMercyRecomp/src/main/native/native_menu_loop.cpp: our own copy of its converted text, changed) -- menu main state loop reading roster_pages_tab, calling native sel_type_step, and running aki_quickmatch title hook natively (replaces mod/gen/patches.py func_80111158 and aki_quickmatch hook). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80111158(recomp_context* ctx);

// func_801113B4: the mod replaced it; taken over WHOLE by native::rom_draw_intro_feature_picture (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ draw_intro_feature_picture (func_801113B4). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_801113B4(recomp_context* ctx);

// func_801118E0: the mod replaced it; taken over WHOLE by native::roster_photo_clamp (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Superstar photo number kept unsigned 0..255 natively (replaces mod/gen/patches.py func_801118E0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_801118E0(recomp_context* ctx, s32 arg0, s32 arg1);

// func_80111FE0: the mod replaced it; taken over WHOLE by native::rom_sum_move_tally (exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp: our own copy of its converted text, changed) -- Native C++ sum_move_tally (func_80111FE0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80111FE0(recomp_context* ctx);

// func_80112B40: the mod replaced it; taken over WHOLE by native::rom_draw_intro_picture_echo (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ draw_intro_picture_echo (func_80112B40). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80112B40(recomp_context* ctx);

// func_80112C6C: the mod replaced it; taken over WHOLE by native::rom_write_record_stats_text (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ write_record_stats_text (func_80112C6C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80112C6C(recomp_context* ctx);

// func_80113124: the mod replaced it; taken over WHOLE by native::rom_write_place_text (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ write_place_text (func_80113124). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80113124(recomp_context* ctx);

// func_801144EC: the mod replaced it; taken over WHOLE by native::roster_select_name_panel (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Superstar Select name panel treats extended ordinals 102+ as Superstars natively (replaces mod/gen/patches.py func_801144EC). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_801144EC(recomp_context* ctx, P<s32> arg0, s32 arg1, s32 arg2);

// func_80114514: the mod replaced it; taken over WHOLE by native::hooks_match_step (exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp: our own copy of its converted text, changed) -- match frame logic step calling arcade_match_step on every return natively (replaces RECOMP_HOOK_RETURN func_80114514). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80114514(recomp_context* ctx);

// func_80114CBC: the mod replaced it; taken over WHOLE by native::roster_story_hud_photo (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Story Mode HUD photo resolves unsigned 0..255 extended photo TEX files natively (replaces mod/gen/patches.py func_80114CBC). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80114CBC(recomp_context* ctx, P<P<s32>> arg0, s32 arg1);

// func_80114FBC: the mod replaced it; taken over WHOLE by native::teams_draw_match_mode_panel (exe/WWFNoMercyRecomp/src/main/native/native_teams.cpp: our own copy of its converted text, changed) -- Superstar Select match mode panel routing through sv_panel_args and extended photo TEX files natively (replaces mod/gen/patches.py func_80114FBC). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80114FBC(recomp_context* ctx, P<s32> arg0, s32 arg1, u32 arg2, u32 arg3, P<s32> arg4, P<s32> arg5, P<s32> arg6, P<void> arg7);

// func_80115000: the mod replaced it; taken over WHOLE by native::ringstage_match_arrive (exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp: our own copy of its converted text, changed) -- area arrival setup reading native arena arrival spots and calling arcade_rr_match_setup natively (replaces hooks_recomp.c + patches.py func_80115000). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80115000(recomp_context* ctx);

// func_80116130: the mod replaced it; taken over WHOLE by native::six_fwd_80116130 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man entry forwarder calling rw_80116130 natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80116130(recomp_context* ctx);

// func_80116194: the mod replaced it; taken over WHOLE by native::vs_screen_pieces (exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp: our own copy of its converted text, changed) -- the VS screen's venue pieces: our own copy, the pieces from the arena's own table. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_80116194(recomp_context* ctx, P<P<s32>> arg0, s32 arg1, s32 arg2);

// func_801162C8: the mod replaced it; taken over WHOLE by native::six_fwd_801162C8 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man entry forwarder calling rw_801162C8 natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_801162C8(recomp_context* ctx);

// func_8011649C: the mod replaced it; taken over WHOLE by native::vs_screen_card (exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp: our own copy of its converted text, changed) -- the VS card: our own copy, its venue values from the arena's own tables. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8011649C(recomp_context* ctx, P<P<void>> arg0, s32 arg2, s32 arg3);

// func_801166B8: the mod replaced it; taken over WHOLE by native::ringstage_count_out (exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp: our own copy of its converted text, changed) -- the count-out: our own copy, none past the old door line (as in the stage area). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_801166B8(recomp_context* ctx, s32 arg0);

// func_80116CC4: the mod replaced it; taken over WHOLE by native::rom_part_edit_page_run (exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp: our own copy of its converted text, changed) -- Native C++ part_edit_page_run (func_80116CC4). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80116CC4(recomp_context* ctx);

// func_80116CDC: the mod replaced it; taken over WHOLE by native::story_count_out_check (exe/WWFNoMercyRecomp/src/main/native/native_story.cpp: our own copy of its converted text, changed) -- match end and count-out dispatcher routing count-outs through story_co_call natively (replaces mod/gen/patches.py func_80116CDC). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80116CDC(recomp_context* ctx, s32 arg0, s32 arg2, s32 arg3);

// func_8011723C: the mod replaced it; taken over WHOLE by native::rumble_elim_check (exe/WWFNoMercyRecomp/src/main/native/native_rumble.cpp: our own copy of its converted text, changed) -- Royal Rumble and Survivor Series elimination check migrated natively from mod/src/logic.c and teams.c (replaces RECOMP_PATCH func_8011723C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_8011723C(recomp_context* ctx, s32 arg0);

// func_80117438: the mod replaced it; taken over WHOLE by native::six_fwd_80117438 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man entry forwarder calling rw_80117438 natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80117438(recomp_context* ctx);

// func_8011851C: the mod replaced it; taken over WHOLE by native::rom_draw_header_picture (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ draw_header_picture (func_8011851C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8011851C(recomp_context* ctx);

// func_80118A20: the mod replaced it; taken over WHOLE by native::six_fwd_80118A20 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man entry forwarder calling rw_80118A20 natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80118A20(recomp_context* ctx);

// func_80118C2C: the mod replaced it; taken over WHOLE by native::rom_slide_intro_layer (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ slide_intro_layer (func_80118C2C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80118C2C(recomp_context* ctx);

// func_80118DC0: the mod replaced it; taken over WHOLE by native::rom_time_in_window (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ time_in_window (func_80118DC0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80118DC0(recomp_context* ctx);

// func_801190D4: the mod replaced it; taken over WHOLE by native::rom_animate_intro_layers (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ animate_intro_layers (func_801190D4). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_801190D4(recomp_context* ctx);

// func_801196E8: the mod replaced it; taken over WHOLE by native::rom_draw_card_page_panel (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ draw_card_page_panel (func_801196E8). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_801196E8(recomp_context* ctx);

// func_801199F0: the mod replaced it; taken over WHOLE by native::rumble_next_entrant (exe/WWFNoMercyRecomp/src/main/native/native_rumble.cpp: our own copy of its converted text, changed) -- Royal Rumble next-entrant slot manager honoring arcade/F2 clock and player slot holds natively (replaces RECOMP_PATCH func_801199F0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_801199F0(s32 arg0);

// func_80119A60: the mod replaced it; taken over WHOLE by native::roster_caw_photo_grid (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- CAW photo grid resolves extended 100..255 photo CI4/TLUT files natively (replaces mod/gen/patches.py func_80119A60). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_80119A60(recomp_context* ctx, s32 arg0, s32 arg1, s32 arg2);

// func_80119C28: the mod replaced it; taken over WHOLE by native::six_fwd_80119C28 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man entry forwarder calling rw_80119C28 natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80119C28(recomp_context* ctx);

// func_80119CB8: the mod replaced it; taken over WHOLE by native::roster_caw_photo_preview (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- CAW photo preview resolves extended 100..255 photo CI4/TLUT files natively (replaces mod/gen/patches.py func_80119CB8). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80119CB8(recomp_context* ctx, s32 arg0, s32 arg1, s32 arg2);

// func_8011A250: the mod replaced it; taken over WHOLE by native::roster_survival_result_photo (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Survival result screen resolves unsigned 0..255 extended photo TEX files natively (replaces mod/gen/patches.py func_8011A250). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8011A250(recomp_context* ctx, P<P<void>> arg0);

// func_8011B47C: the mod replaced it; taken over WHOLE by native::rom_place_menu_actor (exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp: our own copy of its converted text, changed) -- Native C++ place_menu_actor (func_8011B47C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8011B47C(recomp_context* ctx);

// func_8011B9E8_ovl_c: the mod replaced it; taken over WHOLE by native::rom_update_menu_actor (exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp: our own copy of its converted text, changed) -- Native C++ update_menu_actor (func_8011B9E8_ovl_c). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8011B9E8_ovl_c(recomp_context* ctx);

// func_8011C1C8: the mod replaced it; taken over WHOLE by native::rom_directions_to_men_along_side (exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp: our own copy of its converted text, changed) -- Native C++ directions_to_men_along_side (func_8011C1C8). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8011C1C8(recomp_context* ctx);

// func_8011CE80: the mod replaced it; taken over WHOLE by native::rom_draw_menu_picture_in_span (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ draw_menu_picture_in_span (func_8011CE80). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8011CE80(recomp_context* ctx);

// func_8011D2F8: the mod replaced it; taken over WHOLE by native::entrance_effect_sets (exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp: our own copy of its converted text, changed) -- the entrance close shots' effect sets: our own copy, the sets from the arena's own table. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8011D2F8(recomp_context* ctx, s32 arg0, s32 arg1, s32 arg2);

// func_8011D734: the mod replaced it; taken over WHOLE by native::rom_place_effect_records (exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp: our own copy of its converted text, changed) -- Native C++ place_effect_records (func_8011D734). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8011D734(recomp_context* ctx);

// func_8011DCC4: the mod replaced it; taken over WHOLE by native::photos_vs_screen_panel (exe/WWFNoMercyRecomp/src/main/native/native_photos.cpp: our own copy of its converted text, changed) -- VS screen portrait and name panel resolving unsigned 0..255 extended photo TEX files and expanded Superstar check natively (replaces mod/gen/patches.py func_8011DCC4). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8011DCC4(recomp_context* ctx);

// func_8011E2B4: the mod replaced it; taken over WHOLE by native::rom_draw_scroll_bar (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ draw_scroll_bar (func_8011E2B4). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8011E2B4(recomp_context* ctx);

// func_8011F40C: the mod replaced it; taken over WHOLE by native::rom_ovl_d_superstar_select_run (exe/WWFNoMercyRecomp/src/main/native/native_rom_final.cpp: our own copy of its converted text, changed) -- Native C++ ovl_d page 2 CAW/Edit Superstar Select run handler. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8011F40C(recomp_context* ctx);

// func_80120A74: the mod replaced it; taken over WHOLE by native::roster_page_editor_swap (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Page Editor Superstar swap and compact over roster_pages_tab natively (replaces mod/gen/patches.py func_80120A74). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80120A74(recomp_context* ctx, P<void> arg0);

// func_801214C8: the mod replaced it; taken over WHOLE by native::roster_page_editor_build (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Page Editor page list builder reads roster_pages_tab natively (replaces mod/gen/patches.py func_801214C8). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_801214C8(recomp_context* ctx, P<void> arg0, s32 arg1, s32 arg2);

// func_80121BA0: the mod replaced it; taken over WHOLE by native::rom_draw_keyboard_panel_row (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ draw_keyboard_panel_row (func_80121BA0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80121BA0(recomp_context* ctx);

// func_80122660: the mod replaced it; taken over WHOLE by native::roster_edit_photo_tile (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- edit screen photo grid tile resolves unsigned 0..255 extended photo CI4/TLUT files natively (replaces mod/gen/patches.py func_80122660). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80122660(recomp_context* ctx, s32 arg0, s32 arg1, s32 arg2, s32 arg3, u8 arg4, s32 arg5);

// func_80122C40: the mod replaced it; taken over WHOLE by native::roster_edit_photo_big (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- edit screen large photo preview resolves unsigned 0..255 extended photo CI4/TLUT files natively (replaces mod/gen/patches.py func_80122C40). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80122C40(recomp_context* ctx, s32 arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4, u8 arg5);

// func_80123588: the mod replaced it; taken over WHOLE by native::photos_championship_panel (exe/WWFNoMercyRecomp/src/main/native/native_photos.cpp: our own copy of its converted text, changed) -- Championship panel resolves unsigned 0..255 extended photo TEX files natively (replaces mod/gen/patches.py func_80123588). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80123588(recomp_context* ctx, P<s32> arg0, P<void> arg1, s32 arg2);

// func_801256FC: the mod replaced it; taken over WHOLE by native::rom_copy_superstar_costume (exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp: our own copy of its converted text, changed) -- Native C++ copy_superstar_costume (func_801256FC). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_801256FC(recomp_context* ctx);

// func_80126124: the mod replaced it; taken over WHOLE by native::rom_draw_bracket_entrant_plate (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ draw_bracket_entrant_plate (func_80126124). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80126124(recomp_context* ctx);

// func_8012BBB0: the mod replaced it; taken over WHOLE by native::photos_match_card_row (exe/WWFNoMercyRecomp/src/main/native/native_photos.cpp: our own copy of its converted text, changed) -- Match card row resolves unsigned 0..255 extended photo TEX files natively (replaces mod/gen/patches.py func_8012BBB0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8012BBB0(recomp_context* ctx, P<P<s32>> arg0, P<void> arg1, P<void> arg2, s32 arg3);

// func_8012D82C: the mod replaced it; taken over WHOLE by native::walls_look_ahead (exe/WWFNoMercyRecomp/src/main/native/native_arena_walls.cpp: our own copy of its converted text, changed) -- the CPU's look ahead: our own copy, row 0 of its table the arena's look list in play. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_8012D82C(recomp_context* ctx, P<void> arg0, s32 arg1, P<f32> arg2, P<s32> arg3);

// func_8012DDD8: the mod replaced it; taken over WHOLE by native::floor_zone_at (exe/WWFNoMercyRecomp/src/main/native/native_arena_walls.cpp: our own copy of its converted text, changed) -- the floor zone under a point: our own copy, row 0 of its table the arena's floor zones in play. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8012DDD8(recomp_context* ctx, f32 arg0, f32 arg1, P<s32> arg2);

// func_8012F9CC: the mod replaced it; taken over WHOLE by native::ringstage_pose (exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp: our own copy of its converted text, changed) -- a man's pose: our own copy, lifted by the ground under him (y stays the game's 0 / 90) -- the ring and stage one area. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8012F9CC(recomp_context* ctx, P<void> arg0, s32 arg1, s32 arg2);

// func_8012FEDC: the mod replaced it; taken over WHOLE by native::six_fwd_8012FEDC (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man entry forwarder calling rw_8012FEDC natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8012FEDC(recomp_context* ctx);

// func_80130878: the mod replaced it; taken over WHOLE by native::movex_anim (exe/WWFNoMercyRecomp/src/main/native/native_movex.cpp: our own copy of its converted text, changed) -- wrestler move animation file resolver for custom/library moves natively (replaces RECOMP_PATCH func_80130878). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: s32 func_80130878(P<void> arg0, s32 arg1);

// func_801308FC: the mod replaced it; taken over WHOLE by native::six_fwd_801308FC (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man entry forwarder calling rw_801308FC natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_801308FC(recomp_context* ctx);

// func_8013092C: the mod replaced it; taken over WHOLE by native::six_fwd_8013092C (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man entry forwarder calling rw_8013092C natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8013092C(recomp_context* ctx);

// func_80130DF0: the mod replaced it; taken over WHOLE by native::rom_format_money (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ format_money (func_80130DF0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80130DF0(recomp_context* ctx);

// func_8013140C: the mod replaced it; taken over WHOLE by native::ringstage_replay_pose (exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp: our own copy of its converted text, changed) -- the replay's pose: our own copy, the recorded place lifted the same way. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8013140C(recomp_context* ctx);

// func_80131860: the mod replaced it; taken over WHOLE by native::rom_step_team_slot (exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp: our own copy of its converted text, changed) -- Native C++ step_team_slot (func_80131860). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80131860(recomp_context* ctx);

// func_8013486C: the mod replaced it; taken over WHOLE by native::roster_rumble_fill_field (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Royal Rumble entrant field fill across all roster_pages_n pages with stall termination natively (replaces mod/gen/patches.py func_8013486C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8013486C(recomp_context* ctx);

// func_80134C74: the mod replaced it; taken over WHOLE by native::rom_build_hundred_opponent_list (exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp: our own copy of its converted text, changed) -- Native C++ build_hundred_opponent_list (func_80134C74). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80134C74(recomp_context* ctx);

// func_801366E4: the mod replaced it; taken over WHOLE by native::rom_import_gb_superstar_as_c00 (exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp: our own copy of its converted text, changed) -- Native C++ import_gb_superstar_as_c00 (func_801366E4). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_801366E4(recomp_context* ctx);

// func_8013697C: the mod replaced it; taken over WHOLE by native::rom_fill_extra_slots_with_allies (exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp: our own copy of its converted text, changed) -- Native C++ fill_extra_slots_with_allies (func_8013697C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8013697C(recomp_context* ctx);

// func_801378B8: the mod replaced it; taken over WHOLE by native::roster_select_page_list (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Superstar Select page list popup across all roster_pages_n pages natively (replaces mod/gen/patches.py func_801378B8). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_801378B8(recomp_context* ctx, s32 arg0);

// func_8013843C: the mod replaced it; taken over WHOLE by native::rom_simulate_match_result (exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp: our own copy of its converted text, changed) -- Native C++ simulate_match_result (func_8013843C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8013843C(recomp_context* ctx);

// func_8013B24C: the mod replaced it; taken over WHOLE by native::rom_after_match_next_screen (exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp: our own copy of its converted text, changed) -- Native C++ after_match_next_screen (func_8013B24C). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8013B24C(recomp_context* ctx);

// func_8013C5B0: the mod replaced it; taken over WHOLE by native::roster_superstars_list (exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp: our own copy of its converted text, changed) -- Superstars stats list collected across all roster_pages_n pages natively (replaces mod/gen/patches.py func_8013C5B0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8013C5B0(recomp_context* ctx, s32 arg0);

// func_8013CBAC: the mod replaced it; taken over WHOLE by native::hooks_match_moves_unpack (exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp: our own copy of its converted text, changed) -- match moveset unpacker calling roster_match_moves_pre/post around proved body natively (replaces RECOMP_HOOK/RETURN func_8013CBAC). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8013CBAC(recomp_context* ctx);

// func_8013F820: the mod replaced it; taken over WHOLE by native::six_fwd_8013F820 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man entry forwarder calling rw_8013F820 natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_8013F820(recomp_context* ctx);

// func_80140400: the mod replaced it; taken over WHOLE by native::rom_step_results_table_reveal (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ step_results_table_reveal (func_80140400). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80140400(recomp_context* ctx);

// func_801405C8: the mod replaced it; taken over WHOLE by native::rom_restore_editor_parts (exe/WWFNoMercyRecomp/src/main/native/native_rom_menus.cpp: our own copy of its converted text, changed) -- Native C++ restore_editor_parts (func_801405C8). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_801405C8(recomp_context* ctx);

// func_80140694: the mod replaced it; taken over WHOLE by native::rom_give_wrestler_object (exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp: our own copy of its converted text, changed) -- Native C++ give_wrestler_object (func_80140694). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80140694(recomp_context* ctx);

// func_80141508: the mod replaced it; taken over WHOLE by native::ringstage_thrown_object_hits (exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp: our own copy of its converted text, changed) -- a thrown object: our own copy, its height against the man's real height (his lift). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80141508(recomp_context* ctx, s32 arg0);

// func_80141F58: the mod replaced it; taken over WHOLE by native::rom_palette_to_alpha_mask (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ palette_to_alpha_mask (func_80141F58). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80141F58(recomp_context* ctx);

// func_80142B28: the mod replaced it; taken over WHOLE by native::ringstage_weapon_pull (exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp: our own copy of its converted text, changed) -- a weapon in reach: our own copy, its height against the man's real height (his lift). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80142B28(recomp_context* ctx, P<void> arg0);

// func_80142CB4: the mod replaced it; taken over WHOLE by native::rom_list_objects_by_distance (exe/WWFNoMercyRecomp/src/main/native/native_rom_match.cpp: our own copy of its converted text, changed) -- Native C++ list_objects_by_distance (func_80142CB4). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80142CB4(recomp_context* ctx);

// func_80143EF0: the mod replaced it; taken over WHOLE by native::rom_build_symbol_text (exe/WWFNoMercyRecomp/src/main/native/native_rom_gfx_ui.cpp: our own copy of its converted text, changed) -- Native C++ build_symbol_text (func_80143EF0). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void func_80143EF0(recomp_context* ctx);

// recomp_entrypoint: the mod replaced it; taken over WHOLE by native::rom_recomp_entrypoint (exe/WWFNoMercyRecomp/src/main/native/native_rom_os.cpp: our own copy of its converted text, changed) -- Native C++ ROM boot entrypoint (BSS clear & jump to 0x80000460). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void recomp_entrypoint(recomp_context* ctx);

// rw_80117438: the mod replaced it; taken over WHOLE by native::six_rw_80117438 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man match result decision for up to 32 slots ported natively (0-diff over 200k fuzz tests). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void rw_80117438(recomp_context* ctx);

// rw_80119C28: the mod replaced it; taken over WHOLE by native::six_rw_80119C28 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man winner-to-show selection for up to 32 slots ported natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void rw_80119C28(recomp_context* ctx);

// rw_cam_view_a1: the mod replaced it; taken over WHOLE by native::six_rw_cam_view_a1 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man wide camera view mask stub (a1) ported natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void rw_cam_view_a1(recomp_context* ctx);

// rw_cam_view_s5: the mod replaced it; taken over WHOLE by native::six_rw_cam_view_s5 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man wide camera view mask stub (s5) ported natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void rw_cam_view_s5(recomp_context* ctx);

// rw_colrec_fill_s: the mod replaced it; taken over WHOLE by native::six_rw_colrec_fill_s (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man results table column record fill stub ported natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void rw_colrec_fill_s(recomp_context* ctx);

// rw_contacts_s0: the mod replaced it; taken over WHOLE by native::six_rw_contacts_s0 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man contact list pointer stub ported natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void rw_contacts_s0(recomp_context* ctx);

// rw_dlbase_s2: the mod replaced it; taken over WHOLE by native::six_rw_dlbase_s2 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man display list base register stub ported natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void rw_dlbase_s2(recomp_context* ctx);

// rw_namebuf_s1: the mod replaced it; taken over WHOLE by native::six_rw_namebuf_s1 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man HUD name buffer address stub ported natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void rw_namebuf_s1(recomp_context* ctx);

// rw_prop_append: the mod replaced it; taken over WHOLE by native::six_rw_prop_append (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man capped prop append stub ported natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void rw_prop_append(recomp_context* ctx);

// rw_run_overlay: the mod replaced it; taken over WHOLE by native::six_rw_run_overlay (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man overlay runner setting main-thread wrestler count ported natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void rw_run_overlay(recomp_context* ctx);

// rw_tl_call: the mod replaced it; taken over WHOLE by native::teams_target_list (exe/WWFNoMercyRecomp/src/main/native/native_teams.cpp: our own copy of its converted text, changed) -- action target list filtering teammates in N-on-N team matches migrated natively from mod/src/teams.c (replaces RECOMP_PATCH rw_tl_call). Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void rw_tl_call(recomp_context* ctx);

// rw_wrap_s1_v0: the mod replaced it; taken over WHOLE by native::six_rw_wrap_s1_v0 (exe/WWFNoMercyRecomp/src/main/native/native_six_rw.cpp: our own copy of its converted text, changed) -- six-man round-robin wrap stub ported natively. Proved play-identical by lockstep parity in the game, not by the tester.
// whole native override: void rw_wrap_s1_v0(recomp_context* ctx);

}  // namespace game

// The way in from code that's still translated (the originals tier): from the N64's registers to parameters, and the result back.

extern "C" void func_80000450(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_nop_80000450();   // (whole native override: no converted original)
}

extern "C" void func_800004D0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_boot_idle_thread(ctx);   // (whole native override: no converted original)
}

extern "C" void func_80001580(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::hooks_camera_build(lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_800017D0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_centre_draw_object_on_mesh(lift_arg<P<void>>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_80002268(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::gameplay_scene_world_matrices(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::func_80002268)
}

extern "C" void func_800024F8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_draw_node_in_view(static_cast<u32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_800028B4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::gameplay_scene_emit(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (whole native override: no converted original)
}

extern "C" void func_80002BB4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::hooks_frame_list_begin(static_cast<u32>(ctx->r4), static_cast<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_80002DE4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::hooks_frame_list_end(P<s32>(static_cast<u32>(ctx->r4)), static_cast<s32>(ctx->r5), static_cast<s32>(ctx->r6), static_cast<s32>(ctx->r7));   // (whole native override: no converted original)
}

extern "C" void func_80002FA4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_build_frame(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (whole native override: no converted original)
}

extern "C" void func_800037EC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::media_play_sound(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_80003BD0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::files_info(P<void>(static_cast<u32>(ctx->r4)), static_cast<u32>(ctx->r5));   // (whole native override: no converted original)
}

extern "C" void func_80003C94(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<P<void>>(native::files_read(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (whole native override: no converted original)
}

extern "C" void func_80004EE8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::gameplay_save_write());   // (whole native override: no converted original)
}

extern "C" void func_800075DC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_unpack_moveset_slots(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<s16>>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_80009594(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_number_unit_suffix(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_8000A470(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::nameplate_font(lift_arg<s32>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_8000A6DC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::roster_page_of_fwd(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_8000A758(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::roster_page_of_back(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_8000A7D8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::roster_page_box(lift_arg<u32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_8000AAF4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::media_entrance_song(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_8000AB64(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::media_entrance_fx(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_8000AB9C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::roster_photo_unsigned(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_8000AE38(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<u32>(native::roster_ord_to_id(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_8000AE78(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::roster_id_to_ord(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_8000B004(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_build_pages_native();   // (whole native override: no converted original)
}

extern "C" void func_8000B4B8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::roster_record(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_8000B560(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::roster_moves(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_8000B834(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_build_record(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_8000B914(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_load_moves(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (whole native override: no converted original)
}

extern "C" void func_8000B9B0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_build_all();   // (whole native override: no converted original)
}

extern "C" void func_8000F3B0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_draw_picture_tiled(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 36)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 40)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 44)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 48)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 52)));   // (whole native override: no converted original)
}

extern "C" void func_80011340(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::movex_anim_stream(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (whole native override: no converted original)
}

extern "C" void func_80011A54(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::movex_anim_frames(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_80011A78(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->f0.fl = native::movex_anim_speed(lift_arg<s32>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_80011AC0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<u32>(native::movex_anim_endpose(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_80011AE8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<u32>(native::movex_anim_pose_now(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_80011BD8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::movex_anim_details(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (whole native override: no converted original)
}

extern "C" void func_80011D30(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::movex_anim_recpart(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_80012130(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::bones_anim_drive(lift_arg<u32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<u32>(ctx->r6), lift_arg<P<void>>(ctx->r7), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)));   // (whole native override: no converted original)
}

extern "C" void func_80012BE0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::bones_build_skeleton(lift_arg<s32>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_80012F48(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::bones_anim_settle(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_80013234(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::bones_anim_step(lift_arg<s32>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_800132D8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::bones_anim_blend(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (whole native override: no converted original)
}

extern "C" void func_80014494(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::ringstage_place_shadow(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_80014E44(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::skel_show(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (whole native override: no converted original)
}

extern "C" void func_80014F5C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::skel_visible(lift_arg<s32>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_80015D8C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::skel_setup(lift_arg<P<void>>(ctx->r4), lift_arg<u32>(ctx->r5));   // (whole native override: no converted original)
}

extern "C" void func_80016464(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::skel_textures(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_80016D2C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::hands_frame();   // (whole native override: no converted original)
}

extern "C" void func_80017C64(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::media_play_song(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_80018258(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_fwd_80018258();   // (whole native override: no converted original)
}

extern "C" void func_8001858C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::parts_param_colours(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (whole native override: no converted original)
}

extern "C" void func_80018A3C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::parts_build_model(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (whole native override: no converted original)
}

extern "C" void func_800199CC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::skel_pal_group_a(lift_arg<s32>(ctx->r4), lift_arg<P<s16>>(ctx->r5), lift_arg<P<u8>>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (whole native override: no converted original)
}

extern "C" void func_80019B38(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::skel_pal_group_b(lift_arg<s32>(ctx->r4), lift_arg<P<s16>>(ctx->r5), lift_arg<P<s8>>(ctx->r6), lift_arg<s32>(ctx->r7));   // (whole native override: no converted original)
}

extern "C" void func_80019C54(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::skel_pal_group_c(lift_arg<s32>(ctx->r4), lift_arg<P<s16>>(ctx->r5), lift_arg<P<s8>>(ctx->r6), lift_arg<s32>(ctx->r7));   // (whole native override: no converted original)
}

extern "C" void func_80019D88(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::skel_build_face_textures(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (whole native override: no converted original)
}

extern "C" void func_8001AC44(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::parts_unpack(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (whole native override: no converted original)
}

extern "C" void func_8001B08C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::table_break_start(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::func_8001B08C)
}

extern "C" void func_8001B0B8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::table_back();   // (native override: the original is game::orig::func_8001B0B8)
}

extern "C" void func_8001B220(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::arena_build_entry(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::func_8001B220)
}

extern "C" void func_8001B3E4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::arena_scene_entry(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::func_8001B3E4)
}

extern "C" void func_8001B548(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::ring_build(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::func_8001B548)
}

extern "C" void func_8001C62C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::ring_rebuild(lift_arg<u32>(ctx->r4));   // (native override: the original is game::orig::func_8001C62C)
}

extern "C" void func_8001CD34(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::arena_crowd_build();   // (native override: the original is game::orig::func_8001CD34)
}

extern "C" void func_8001D354(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::crowd_free();   // (native override: the original is game::orig::func_8001D354)
}

extern "C" void func_8001D4D4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::arena_crowd_rebuild(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::func_8001D4D4)
}

extern "C" void func_8001D8EC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::stage_set_build();   // (whole native override: no converted original)
}

extern "C" void func_8001DA24(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::stage_set_free();   // (whole native override: no converted original)
}

extern "C" void func_8001DA6C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::stage_set_rebuild(lift_arg<s32>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_8001DB4C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::table_setup();   // (whole native override: no converted original)
}

extern "C" void func_8001DF38(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::table_frame();   // (whole native override: no converted original)
}

extern "C" void func_8001E488(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::table_again();   // (whole native override: no converted original)
}

extern "C" void func_8001F088(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::close_scene_pieces_back();   // (native override: the original is game::orig::func_8001F088)
}

extern "C" void func_8001F2D8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::close_scene_build(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_8001FFA8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::close_scene_frame();   // (whole native override: no converted original)
}

extern "C" void func_80020940(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::close_scene_free();   // (native override: the original is game::orig::func_80020940)
}

extern "C" void func_80020B58(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::close_scene_rebuild(lift_arg<u32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_8002173C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::close_scene_show(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::func_8002173C)
}

extern "C" void func_80021980(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::ring_side_rope_points(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (whole native override: no converted original)
}

extern "C" void func_80022178(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_pull_ropes_to_holders();   // (whole native override: no converted original)
}

extern "C" void func_80026F60(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_init_sound_driver(lift_arg<P<void>>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_800295AC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_find_channel_for_track(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_8002B0C0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::themes_audio_dma(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_8002B5B8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_audio_manager_thread(ctx);   // (whole native override: no converted original)
}

extern "C" void func_80034310(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_os_inval_dcache();   // (whole native override: no converted original)
}

extern "C" void func_800343C0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_os_inval_icache();   // (whole native override: no converted original)
}

extern "C" void func_80034440(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_os_writeback_dcache();   // (whole native override: no converted original)
}

extern "C" void func_800344C0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_os_writeback_dcache_all();   // (whole native override: no converted original)
}

extern "C" void func_800344F0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::input_cont_start_read(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_80034570(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::input_cont_get_query(lift_arg<s32>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_80034590(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::input_cont_start_query(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_80034618(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::input_cont_get_read(lift_arg<P<u16>>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_80034B50(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_gu_align_f(lift_arg<s32>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 16)));   // (whole native override: no converted original)
}

extern "C" void func_80034D1C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_gu_rotate_f(lift_arg<s32>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 16)));   // (whole native override: no converted original)
}

extern "C" void func_80035040(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_gu_look_at_f(lift_arg<s32>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 16)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 20)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 24)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 28)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 32)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 36)));   // (whole native override: no converted original)
}

extern "C" void func_800353C0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_gu_look_at(lift_arg<s32>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), __builtin_bit_cast(f32, (u32)ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 16)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 20)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 24)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 28)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 32)), __builtin_bit_cast(f32, (u32)*P<u32>((u32)ctx->r29 + 36)));   // (whole native override: no converted original)
}

extern "C" void func_80037D70(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_os_stub_80037D70();   // (whole native override: no converted original)
}

extern "C" void func_80038050(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_vi_manager_thread(lift_arg<P<void>>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_80039890(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::input_motor_control(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_800399D4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::input_motor_init(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (whole native override: no converted original)
}

extern "C" void func_8003A270(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_pfs_read_write_file(static_cast<u32>(ctx->r4), static_cast<s32>(ctx->r5), static_cast<u8>(ctx->r6), static_cast<s32>(ctx->r7), static_cast<s32>(lift_read32(static_cast<u32>(ctx->r29) + 0x10u)), lift_read32(static_cast<u32>(ctx->r29) + 0x14u)));   // (whole native override: no converted original)
}

extern "C" void func_8003B230(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_pfs_get_status(static_cast<u32>(ctx->r4), static_cast<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_8003C760(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_os_stub_8003C760();   // (whole native override: no converted original)
}

extern "C" void func_8003CCA4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_os_stub_8003CCA4();   // (whole native override: no converted original)
}

extern "C" void func_8003CCBC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_os_stub_8003CCBC();   // (whole native override: no converted original)
}

extern "C" void func_8003CCEC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_os_dispatch_event(ctx);   // (whole native override: no converted original)
}

extern "C" void func_8003CDDC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_os_enqueue_and_yield();   // (whole native override: no converted original)
}

extern "C" void func_8003CF44(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_os_stub_8003CF44();   // (whole native override: no converted original)
}

extern "C" void func_8003E260(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_os_stub_8003E260();   // (whole native override: no converted original)
}

extern "C" void func_8003E280(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_os_stub_8003E280();   // (whole native override: no converted original)
}

extern "C" void func_8003E290(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_os_set_compare();   // (whole native override: no converted original)
}

extern "C" void func_8003E2A0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_os_set_fpc_csr(ctx);   // (whole native override: no converted original)
}

extern "C" void func_8003E2B0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_os_stub_8003E2B0();   // (whole native override: no converted original)
}

extern "C" void func_8003E2C0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_os_stub_8003E2C0();   // (whole native override: no converted original)
}

extern "C" void func_8003E550(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_os_stub_8003E550();   // (whole native override: no converted original)
}

extern "C" void func_8003E5B0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_os_stub_8003E5B0();   // (whole native override: no converted original)
}

extern "C" void func_8003EF00(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_printf_integer_to_text(static_cast<u32>(ctx->r4), static_cast<s8>(ctx->r5));   // (whole native override: no converted original)
}

extern "C" void func_8003FEF4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_ull_div_u32(ctx);   // (whole native override: no converted original)
}

extern "C" void func_8003FFC0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_signed_divide_64(ctx);   // (whole native override: no converted original)
}

extern "C" void func_80040130(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_unsigned_divide_64(ctx);   // (whole native override: no converted original)
}

extern "C" void func_80040150(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_unsigned_mod_64(ctx);   // (whole native override: no converted original)
}

extern "C" void func_800DA494(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_read_microsecond_clock(ctx);   // (whole native override: no converted original)
}

extern "C" void func_800DB9E8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_draw_image_in_tiles_scaled(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 36)));   // (whole native override: no converted original)
}

extern "C" void func_800DBA88(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::media_winner_song());   // (whole native override: no converted original)
}

extern "C" void func_800DCD28(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_draw_text_texture_stretched(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 36)));   // (whole native override: no converted original)
}

extern "C" void func_800DD5F4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_draw_count_out_digit(lift_arg<P<void>>(ctx->r4), __builtin_bit_cast(f32, (u32)ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (whole native override: no converted original)
}

extern "C" void func_800DD740(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::story_card_text(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_800DDCE8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_format_price(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_800DF2C8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::files_sprite_cache_slot(lift_arg<u32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_800DFED0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_fwd_800DFED0(ctx);   // (whole native override: no converted original)
}

extern "C" void func_800E0D20(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_fwd_800E0D20(ctx);   // (whole native override: no converted original)
}

extern "C" void func_800E12F8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_note_match_end_reason(lift_arg<s32>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_800E1E60(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::ringstage_match_frame(lift_arg<s32>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_800E22D8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::media_entrant_song(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_800E2344(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_update_match_camera(lift_arg<s32>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_800E284C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->f0.fl = native::rom_wrap_radians(ctx->f12.fl);   // (whole native override: no converted original)
}

extern "C" void func_800E3020(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_pages_to_save();   // (whole native override: no converted original)
}

extern "C" void func_800E30DC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_pages_from_save_native();   // (whole native override: no converted original)
}

extern "C" void func_800E31C4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_save_one(lift_arg<s32>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_800E3330(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_pack_one(lift_arg<s32>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_800E4450(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_stats_alloc();   // (whole native override: no converted original)
}

extern "C" void func_800E5A44(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_copy_saved(lift_arg<s32>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_800EB0DC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::otf_wrestler_state_190_change_area(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::func_800EB0DC)
}

extern "C" void func_800EB334(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::otf_wrestler_state_193_teeter_at_edge(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::func_800EB334)
}

extern "C" void func_800EBD2C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_fill_contact_list(static_cast<u32>(ctx->r4), static_cast<u32>(ctx->r5));   // (whole native override: no converted original)
}

extern "C" void func_800EC484(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::teams_retarget(static_cast<u32>(ctx->r4), static_cast<u32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_800EC698(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::gameplay_wrestler_set_move(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_800EC940(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_fwd_800EC940(ctx);   // (whole native override: no converted original)
}

extern "C" void func_800EC990(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_fwd_800EC990(ctx);   // (whole native override: no converted original)
}

extern "C" void func_800ECA54(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_measure_move_reach_step(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_800ECCF4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_story_championship_percent_seen(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_800ECDCC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_story_node_chapter(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_800ED130(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::story_set_node(lift_arg<s32>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_800EDCF4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_fwd_800EDCF4(ctx);   // (whole native override: no converted original)
}

extern "C" void func_800EDE48(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_fwd_800EDE48(ctx);   // (whole native override: no converted original)
}

extern "C" void func_800EE130(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_fwd_800EE130(ctx);   // (whole native override: no converted original)
}

extern "C" void func_800EE1F0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<u32>(native::story_branch());   // (whole native override: no converted original)
}

extern "C" void func_800EE3EC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<u32>(native::bigshow_story_rumble(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_800F03F0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::ringstage_cpu_step(lift_arg<s32>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_800F0748(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_draw_picture_script(lift_arg<P<P<s32>>>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_800F6154(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::ringstage_ai_back_to_ring());   // (whole native override: no converted original)
}

extern "C" void func_800F8F48(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_ai_choose_attack_kind_at_lying_target();   // (whole native override: no converted original)
}

extern "C" void func_80107AD0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_draw_text_picture_fitted(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<u32>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (whole native override: no converted original)
}

extern "C" void func_8010958C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::roster_select_step_page(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_80109954(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::photos_caw_main_preview(lift_arg<P<void>>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_80109F88(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::pick_entrance_step(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_8010A084(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_ai_pick_taunt_stick_direction();   // (whole native override: no converted original)
}

extern "C" void func_8010A458(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::otf_reset_menu_state();   // (native override: the original is game::orig::func_8010A458)
}

extern "C" void func_8010A9E8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::roster_select_random());   // (whole native override: no converted original)
}

extern "C" void func_8010B66C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::roster_select_back(lift_arg<P<void>>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_8010BF54(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::roster_select_move_cursor(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_8010C650(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::otf_count_pickable_on_select_page(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::func_8010C650)
}

extern "C" void func_8010C998(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::media_video_select(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_8010CC38(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::story_scene_text(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_8010D1E0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::story_scene_cond(lift_arg<P<void>>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_8010D44C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_menu_back_action(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_8010DAF8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_do_menu_action(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (whole native override: no converted original)
}

extern "C" void func_80110820(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::files_ovlb_pic_load(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_80110B30(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::photos_edit_slot_preview(lift_arg<P<void>>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_80110D7C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::ringstage_running_wall_step(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_80110FD0_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_select_init_page(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (whole native override: no converted original)
}

extern "C" void func_80111158(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::menus_main_loop();   // (whole native override: no converted original)
}

extern "C" void func_801113B4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_draw_intro_feature_picture(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_801118E0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::roster_photo_clamp(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_80111FE0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_sum_move_tally(lift_arg<P<void>>(ctx->r4), lift_arg<P<s32>>(ctx->r5), lift_arg<P<s32>>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_80112B40(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_draw_intro_picture_echo(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (whole native override: no converted original)
}

extern "C" void func_80112C6C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_write_record_stats_text(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (whole native override: no converted original)
}

extern "C" void func_80113124(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_write_place_text(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_801144EC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_select_name_panel(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_80114514(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::hooks_match_step();   // (whole native override: no converted original)
}

extern "C" void func_80114CBC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_story_hud_photo(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (whole native override: no converted original)
}

extern "C" void func_80114FBC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::teams_draw_match_mode_panel(lift_arg<P<s32>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<u32>(ctx->r6), lift_arg<u32>(ctx->r7), lift_arg<P<s32>>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<P<s32>>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<P<s32>>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 28)));   // (whole native override: no converted original)
}

extern "C" void func_80115000(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::ringstage_match_arrive();   // (whole native override: no converted original)
}

extern "C" void func_80116130(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_fwd_80116130(ctx);   // (whole native override: no converted original)
}

extern "C" void func_80116194(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::vs_screen_pieces(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (whole native override: no converted original)
}

extern "C" void func_801162C8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_fwd_801162C8(ctx);   // (whole native override: no converted original)
}

extern "C" void func_8011649C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::vs_screen_card(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (whole native override: no converted original)
}

extern "C" void func_801166B8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::ringstage_count_out(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_80116CC4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_part_edit_page_run(lift_arg<P<void>>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_80116CDC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::story_count_out_check(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_8011723C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rumble_elim_check(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_80117438(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_fwd_80117438(ctx);   // (whole native override: no converted original)
}

extern "C" void func_8011851C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_draw_header_picture(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<u32>(ctx->r5), lift_arg<u32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (whole native override: no converted original)
}

extern "C" void func_80118A20(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_fwd_80118A20(ctx);   // (whole native override: no converted original)
}

extern "C" void func_80118C2C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_slide_intro_layer(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5));   // (whole native override: no converted original)
}

extern "C" void func_80118DC0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_time_in_window(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (whole native override: no converted original)
}

extern "C" void func_801190D4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_animate_intro_layers(lift_arg<s32>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_8011929C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::otf_stables_name_page_enter(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::func_8011929C)
}

extern "C" void func_80119658(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::otf_stables_name_page_run(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::func_80119658)
}

extern "C" void func_801196E8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_draw_card_page_panel(lift_arg<P<P<void>>>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_801199F0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rumble_next_entrant(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_80119A60(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::roster_caw_photo_grid(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (whole native override: no converted original)
}

extern "C" void func_80119C28(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_fwd_80119C28(ctx);   // (whole native override: no converted original)
}

extern "C" void func_80119CB8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_caw_photo_preview(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_8011A250(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_survival_result_photo(lift_arg<P<P<void>>>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_8011B47C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_place_menu_actor(lift_arg<s32>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_8011B5B0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::otf_wrestler_state_13_15_slam_man_into_prop(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::func_8011B5B0)
}

extern "C" void func_8011B9E8_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_update_menu_actor(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_8011C1C8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_directions_to_men_along_side(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_8011CE80(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_draw_menu_picture_in_span(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20))));   // (whole native override: no converted original)
}

extern "C" void func_8011D2F8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::entrance_effect_sets(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_8011D734(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_place_effect_records(ctx->f12.fl, ctx->f14.fl, __builtin_bit_cast(f32, (u32)ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_8011DCC4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::photos_vs_screen_panel(static_cast<u32>(ctx->r4), static_cast<u32>(ctx->r5), static_cast<s32>(ctx->r6), static_cast<s32>(ctx->r7));   // (whole native override: no converted original)
}

extern "C" void func_8011E2B4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_draw_scroll_bar(lift_arg<P<P<void>>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (whole native override: no converted original)
}

extern "C" void func_8011E748(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::otf_wrestler_state_110_go_through_ropes(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::func_8011E748)
}

extern "C" void func_8011EBC0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::otf_wrestler_state_111_climb_into_ring(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::func_8011EBC0)
}

extern "C" void func_8011F40C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_ovl_d_superstar_select_run(static_cast<u32>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_8011F4AC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::otf_draw_select_page_name(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (native override: the original is game::orig::func_8011F4AC)
}

extern "C" void func_8011FDE8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::otf_wrestler_state_154_155_through_ropes_running(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::func_8011FDE8)
}

extern "C" void func_80120A74(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_page_editor_swap(lift_arg<P<void>>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_80120D98_ovl_c(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::otf_draw_select_superstar_card_ovl_c(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::func_80120D98_ovl_c)
}

extern "C" void func_801213A0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::otf_select_pick_rename_stable(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::func_801213A0)
}

extern "C" void func_801214C8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::roster_page_editor_build(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (whole native override: no converted original)
}

extern "C" void func_80121BA0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_draw_keyboard_panel_row(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (whole native override: no converted original)
}

extern "C" void func_801221C4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::otf_make_select_box_title(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::func_801221C4)
}

extern "C" void func_80122660(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_edit_photo_tile(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (whole native override: no converted original)
}

extern "C" void func_80122C40(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_edit_photo_big(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<u8>((u32)*P<u32>((u32)ctx->r29 + 20)));   // (whole native override: no converted original)
}

extern "C" void func_80123588(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::photos_championship_panel(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_801256FC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_copy_superstar_costume(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (whole native override: no converted original)
}

extern "C" void func_80126124(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_draw_bracket_entrant_plate(lift_arg<P<s32>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<u32>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (whole native override: no converted original)
}

extern "C" void func_8012BBB0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::photos_match_card_row(lift_arg<P<P<s32>>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<P<void>>(ctx->r6), lift_arg<s32>(ctx->r7));   // (whole native override: no converted original)
}

extern "C" void func_8012CB8C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::otf_push_out_of_walls_worker(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<u16>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 36))));   // (native override: the original is game::orig::func_8012CB8C)
}

extern "C" void func_8012D2EC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::otf_open_main_menu_page(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::func_8012D2EC)
}

extern "C" void func_8012D58C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::otf_find_wall_at_body_offset(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::func_8012D58C)
}

extern "C" void func_8012D82C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::walls_look_ahead(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<f32>>(ctx->r6), lift_arg<P<s32>>(ctx->r7)));   // (whole native override: no converted original)
}

extern "C" void func_8012DCC0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::otf_relink_walls_for_broken_object(lift_arg<u32>(ctx->r4));   // (native override: the original is game::orig::func_8012DCC0)
}

extern "C" void func_8012DDD8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->f0.fl = native::floor_zone_at(ctx->f12.fl, ctx->f14.fl, lift_arg<P<s32>>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_8012F9CC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::ringstage_pose(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_8012FEDC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_fwd_8012FEDC();   // (whole native override: no converted original)
}

extern "C" void func_80130878(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::movex_anim(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_801308FC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_fwd_801308FC();   // (whole native override: no converted original)
}

extern "C" void func_8013092C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_fwd_8013092C();   // (whole native override: no converted original)
}

extern "C" void func_80130DF0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<u32>(native::rom_format_money(lift_arg<s32>(ctx->r4), lift_arg<u32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_8013140C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::ringstage_replay_pose();   // (whole native override: no converted original)
}

extern "C" void func_80131860(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_step_team_slot(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7)));   // (whole native override: no converted original)
}

extern "C" void func_8013486C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_rumble_fill_field();   // (whole native override: no converted original)
}

extern "C" void func_80134C74(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_build_hundred_opponent_list();   // (whole native override: no converted original)
}

extern "C" void func_80136244(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<P<void>>(native::otf_select_page_name_of_superstar(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::func_80136244)
}

extern "C" void func_801366E4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_import_gb_superstar_as_c00(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6));   // (whole native override: no converted original)
}

extern "C" void func_8013697C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_fill_extra_slots_with_allies();   // (whole native override: no converted original)
}

extern "C" void func_801371EC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::otf_select_page_has_pick(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::func_801371EC)
}

extern "C" void func_80137318(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::otf_offered_index_on_page(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::func_80137318)
}

extern "C" void func_801378B8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_select_page_list(lift_arg<s32>(ctx->r4));   // (whole native override: no converted original)
}

extern "C" void func_8013843C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_simulate_match_result());   // (whole native override: no converted original)
}

extern "C" void func_80139D80(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::otf_dive_lands_on_table_top(lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5)));   // (native override: the original is game::orig::func_80139D80)
}

extern "C" void func_8013B24C(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_after_match_next_screen(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (whole native override: no converted original)
}

extern "C" void func_8013C5B0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::roster_superstars_list(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_8013CBAC(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::hooks_match_moves_unpack(static_cast<s32>(ctx->r4), static_cast<s32>(ctx->r5), P<void>(static_cast<u32>(ctx->r6)));   // (whole native override: no converted original)
}

extern "C" void func_8013F820(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_fwd_8013F820(ctx);   // (whole native override: no converted original)
}

extern "C" void func_8013FEF4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::gameplay_knocked_down_animation(lift_arg<P<void>>(ctx->r4)));   // (native override: the original is game::orig::func_8013FEF4)
}

extern "C" void func_80140400(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_step_results_table_reveal(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_801405C8(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_restore_editor_parts(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (whole native override: no converted original)
}

extern "C" void func_80140694(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_give_wrestler_object(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_80140FD4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::otf_collide_object_with_walls(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::func_80140FD4)
}

extern "C" void func_80141508(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::ringstage_thrown_object_hits(lift_arg<s32>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_80141F58(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::rom_palette_to_alpha_mask(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void func_80142B28(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::ringstage_weapon_pull(lift_arg<P<void>>(ctx->r4)));   // (whole native override: no converted original)
}

extern "C" void func_80142CB4(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_list_objects_by_distance(lift_arg<s32>(ctx->r4), lift_arg<P<void>>(ctx->r5));   // (whole native override: no converted original)
}

extern "C" void func_80143EF0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_build_symbol_text(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r7));   // (whole native override: no converted original)
}

extern "C" void recomp_entrypoint(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::rom_recomp_entrypoint(ctx);   // (whole native override: no converted original)
}

extern "C" void rw_80117438(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::six_rw_80117438(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (whole native override: no converted original)
}

extern "C" void rw_80119C28(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    ctx->r2 = lift_ret<s32>(native::six_rw_80119C28());   // (whole native override: no converted original)
}

extern "C" void rw_cam_view_a1(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_rw_cam_view_a1(ctx);   // (whole native override: no converted original)
}

extern "C" void rw_cam_view_s5(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_rw_cam_view_s5(ctx);   // (whole native override: no converted original)
}

extern "C" void rw_colrec_fill_s(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_rw_colrec_fill_s(ctx);   // (whole native override: no converted original)
}

extern "C" void rw_contacts_s0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_rw_contacts_s0(ctx);   // (whole native override: no converted original)
}

extern "C" void rw_dlbase_s2(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_rw_dlbase_s2(ctx);   // (whole native override: no converted original)
}

extern "C" void rw_namebuf_s1(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_rw_namebuf_s1(ctx);   // (whole native override: no converted original)
}

extern "C" void rw_prop_append(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_rw_prop_append(ctx);   // (whole native override: no converted original)
}

extern "C" void rw_run_overlay(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_rw_run_overlay(ctx);   // (whole native override: no converted original)
}

extern "C" void rw_tl_call(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::teams_target_list(static_cast<u32>(ctx->r4), static_cast<s32>(ctx->r5), static_cast<u32>(ctx->r6), static_cast<u32>(ctx->r7));   // (whole native override: no converted original)
}

extern "C" void rw_wrap_s1_v0(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::six_rw_wrap_s1_v0(ctx);   // (whole native override: no converted original)
}
