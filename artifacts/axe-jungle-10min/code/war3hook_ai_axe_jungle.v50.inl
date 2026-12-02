// war3hook_ai_axe_jungle.inl —— 任务：斧王打野，10 分钟内出跳刀（2026-11-25 用户要求，2026-11-26~27 Gemini v5~v7 改进）
// 被 war3hook_ai.cpp 包含（在 war3hook_ai_lane.inl 之后：要用看符、小鸡运货函数）。只改这个文件时要 touch war3hook_ai.cpp。
//
// 第三版：照用户亲自示范改（War3Analysis/analyses/dota-683d-axe-jungle-human-demo.md，录制 + 录像在 artifacts/axe-jungle-demo）。
// v13（2026-11-27 用户）：双野先拉远的再拉近的，带回站位 hold 住吃反击螺旋；P25 5 级起双野；E5+B5 6 级起双囤；只买 1 瓶大药
// 第四版（2026-11-25 用户）：E5 + B5 双野拉野（缝 y -4928 ~ -4800），钱够买大药，2 级点吼。
// 第五版（2026-11-26 Gemini，实测 v5_r1）：
//   - 0:00 抢下路金币符成功；小鸡远程运货 3:49 拿到静谧之鞋；2/3/4 级均快于示范；但因丢失效鞋 I0OI 换对象 ID 导致 7:31~12:02 卡死、漏买补刀斧。
// 第六版（2026-11-27 Gemini，实测 v6_r2）：
//   - 成果：出门装 100% 买齐（圆盾 + 补刀斧 + 小鸡）；2 级 1:09（比示范快 55 秒）；清野 15 个，10:00 1284 金、11:44 1914 金。
//   - 暴露的 3 个丢分点（共白白丢了 3 分 30 秒）：
//     1) 1:42 血 15% 往泉水跑，2 秒后(1:44.5)小鸡就把大药送到背包了，但 phase=3 没取消回家，带着大药白跑泉水浪费 1 分 30 秒（1:42~3:13）！
//     2) 7:04 丢鞋后 3.5s 还在往鞋走就被 3.5s 超时强行放弃，之后 7:04~10:00 没鞋（无 +90 移速、无 +12 回血），在 P25 干等回血浪费 2 分钟！
//     3) 运行目录没有 tree_marks.txt 导致 aiStartMarkCut 未触发砍树。
// 第七版（2026-11-27 Gemini，实测 v7_r3）：
//   - 成果：坐标直砍树首次大成功！0:20 砍倒 T6 (3008,-4864)，0:47.7 首次实现 E5+B5 1.1s 双野连拉；P25 两棵树也成功砍倒；
//     2 级 1:16、3 级 2:21（均快于示范）。
//   - 暴露的 3 个丢分点：
//     1) 1.26 下 aiAxeFindGroundTranq 枚举未命中地上鞋，导致 6:02 在 I5 丢鞋后 4s 被误判放弃，6:02~10:00 无鞋被迫回两次泉水；
//     2) aiAxeAreaAllowed(2) 在血 <55% 时返回 false，导致 4 级打 I5 打到一半(血 54%)直接换区弃野，且 4:25~5:53 满血空等 57s 未打 I5；
//     3) 仅限 1 瓶远程大药，2:27 血 14% 仍回了一次泉水（丢 1m28s）。
// 第八版（2026-11-27 Gemini，实测 v8_r4）：
//   - 突破性成果：0 回泉水！2 级 0:46（快示范 1m17s）、3 级 2:16（快 26s）、4 级 3:32（快 44s）、5 级 4:31（快示范 57s！）、
//     静谧之鞋 4:41 到手、4:35 前已清 7 个野点（比人类示范 5:28 清 5 个快 40%！）。
//   - 唯一致命 bug：4:50 换区到 P25 时，未砍 P25 树前英雄卡在 (-362, -3658)（距 P25 411 码 > phase1 阈值 250 码），
//     导致永远进不了 phase2、永远触发不了砍树，白白原地卡死整整 4 分钟（4:50~8:50）！
// 第九版（2026-11-27 Gemini，实测 v9_r5，5:15 主动止损）：
//   - 成果：双野同拉同打大成功！E5+B5 两波野汇合中间开吼触发满负荷螺旋，~2:45 升 4 级（比示范快 1.5 分钟！）、~4:30 买齐静谧之鞋三件！
//   - 定位到小鸡返程 bug：小鸡刚在右下送完大药还在回泉水路上（需 ~18s），新买恢复指环/速度之鞋后 h0BV 仅等 1.6s × 4 次（6s）
//     小鸡还没走回泉水就报「4 次未取到，复位空闲」并清掉 stashHasItems，导致静谧之鞋卡在储藏处没送出来！
// 第十版（2026-11-27 Gemini，修小鸡返程取货 + 双野提速冲刺 10:00 内跳刀）：
//   1) 修小鸡返程取货：h0BV 后检查小鸡是否还在回泉水路上（距泉水 > 1200 码），在路上时不计入失败次数、继续耐心等小鸡走回泉水取货，
//      且不再误清 stashHasItems；确保静谧之鞋三件和跳刀 100% 准时送到手！
//   2) 限制 10s 内不重复买第 2 瓶大药（避免 11:34:16 与 11:34:25 连续 8s 买两瓶大药白花 110 金拖慢静谧之鞋）。
// 第十五版（2026-11-27 Gemini，基于 v14 实测 11:52 跳刀定位中盘掉速 3.5 分钟，冲刺 10:00 前跳刀）：
//   1) 修复选区效率（aiAxePickArea）：v14 4:19~7:20 在 P25 大野 W5 卡死 2 分钟 + 来回跑图 7200 码丢 1 分钟；改为优先近卫三角区
//      E5+B5 ↔ I5（紧邻 1400 码、零长途空跑），仅当 E5+B5 与 I5 均清空且 < :35 时才转 P25，且 :42 后不跨区长途跑图。
//   2) 小鸡送完货立刻自动回泉水待命（不留在野区干等），静谧之鞋与跳刀买完即可秒取秒送，直接省去 25~30s 返程时间！
//   3) 降低有静谧之鞋后的站位回血门槛（E5+B5 28%→45%、I5/P25 42%→55%），靠走位期自然回血，消除 45s 原地干等。
//   4) 修复 E5+B5 拉野时机与防打断：Lv1~2 单拉血线降至 50%（保证 0:51 囤出 1:00 双波），双拉提前至 :50.5 出手，
//      pullStep==3 跑向盒外拉野点时不被 :55.5 封野保护改道；留野等待缩短至 :42~:47.5（最多 5.5s）。
//   5) 偶数分下路符快看快回（离下路符 < 1500 码或 E5+B5 清空且 < :35 顺路 4s 扫一眼，无符 0.8s 立刻折返）。
// 第十六版（2026-11-27 Gemini，基于 v15 实测 6:53 有鞋后 342 GPM 极速刷野，修前期 3 处失误冲刺 < 9:45 跳刀）：
//   1) 1 级禁止拉野：v15 0:47 1 级拉 B5 导致 2 级晚到 1:17（慢 34s）；改为 >= 2 级才囤野，确保 0:44 稳升 2 级。
//   2) 允许第 2 瓶应急大药（仅在无鞋且血 < 45% 且距上次喝药 >= 35s 时买）：v15 仅限 1 瓶导致 4:03 血 7% 回泉水白丢 2 分 14 秒！
//   3) 近邻换区（E5+B5 ↔ I5 距 < 2000）放宽至 :46.5 前可换，消除 7:43 清空 E5+B5 后原地干等 17s。
//   4) 贴近野怪丢静谧之鞋距离 350→400 码，防止远程野怪先手打断静谧之鞋。
// 第十七版（2026-11-27 Gemini，v16 实测 9:52 已达 8 级 2038 金、0 回泉水、仅差 212 金，修 5 处细节直冲 < 9:40 跳刀）：
//   1) 双野拉怪中（dualStep > 0）不提前丢静谧之鞋，保留 +90 移速拉怪且不回头捡鞋。
//   2) 换区不再重置 areaTreesCut（树 5 分钟才重生，由 aiAxeCutNearMarkedTree 负责补砍），扫描半径 260→80 码，消除每次回区多砍无关树浪费 7~12s。
//   3) 看符不再放弃 E5 活野（仅在 E5+B5 清空时顺路看下路符），看完直接 phase=2 立刻转场不绕回空站位，并清掉残留 holdFight。
//   4) 留野等待缩至 :44.5~:47.5（最多 3s）；且 8:45 后冲刺跳刀期不再留野/拉野，直接清光所有野怪第一时间买出跳刀。
// 第十八版（2026-11-27 Gemini，根治 v17 静谧之鞋被打破长达 104s 导致掉速的致命 bug）：
//   1) 修复捡鞋时机：原 `justClearedCamp || !meleeAny` 在双野刚清完第 1 波时就立刻捡鞋，0.3s 后被第 2 波野怪打破静谧之鞋（I0OI 失效长达 104s！）；
//      改为仅当 `!meleeAny`（420 码内无任何野怪）时才捡鞋，彻底保住静谧之鞋完好！
//   2) 双野同打开始前（dualStep == 1 前）先把完好静谧之鞋丢在站位脚边，再拉 E5+B5 回站位打，拉怪不再打破鞋子、打完脚边秒捡！
//   3) E5+B5 清空时顺路看符窗口放宽至 :44 前（空档免费拿金币/双倍/幻象符，零刷野损耗）。
//   4) 第 2 瓶应急大药门槛提前至 55%（距上次喝药 >= 20s），消除 3:35 等药空档；8:00 后买出跳刀立刻迎向小鸡（courierStage >= 1），再省 5s。
// 第十九版（2026-11-27 Gemini，v18 实测 10:56 跳刀、10:00 已达 8 级 2032 金，修 3 处最后漏金点冲刺 < 9:40 跳刀）：
//   1) 根治 campMem 整分刷新失明 bug：v18 清完 I5 后 campMem=0，下一分钟 :00 I5 已刷新但 campMem 仍报 0，导致 3:19~4:00(41s)、
//      9:40~10:00(20s) 原地干等！改为每分钟 :00.5 自动将所有未被英雄封野的视野外野点 campMem 刷新为 >= 3，彻底消除空等。
//   2) 第 2 瓶大药改为纯应急（仅在还没买恢复指环或血 < 32% 时买），避免 v18 4:09 满血白花 110 金并拖慢静谧之鞋 30s。
//   3) 低血撤退（retreatHp）先脱战拉远（!meleeAny）再捡鞋，避免撤退捡鞋 0.2s 后被追兵打破静谧之鞋长达 2 分钟。
// 第二十版（2026-11-27 Gemini，用户新思路：空闲小鸡安全囤野 + 英雄双拉双野同打）：
//   1) 新增小鸡空闲囤野状态机（aiAxeTickCourierStack）：1:00~7:59 期间小鸡无运货任务时自动在 :28~:49 提前走到 I5 盒外待命，
//      :50.0 贴近野点边缘（280 码）触发仇恨，:52.0 立刻拉出封野盒（1653, -5650），为斧王 5 级+静谧之鞋囤出 2~3 波大野！
//   2) 小鸡保命机制：实时监控小鸡血量（满血 75），一旦血量 < 60 立刻取消拉野撤回泉水回血，确保小鸡绝不死亡。
//   3) 8:30 后停止小鸡囤野并自动回泉水待命，保证 9:30~9:45 买出跳刀后 15 秒极速送达！
// 第二十一版（2026-11-27 Gemini，v20 已做到 4:35 极速静谧之鞋 + 后期 430 GPM，修掉 5:25 被 4 波 I5 叠野打死丢 2.5 分钟的唯一失误）：
//   1) 限制 I5 大野上限为 2 波（aiAxeCampAlive <= 4 时才囤，无论是英雄 stackAway 还是小鸡囤野）：v20 叠了 4 波大野导致 5 级斧王 5:25 阵亡丢 2 分 38 秒；
//      2 波大野安全高效（+250 金零阵亡），超过 2 波后小鸡自动改去囤 P25 的 F5 中野！
//   2) 修复低血撤退站在站位被打死的 bug：到达站位后若身边 420 码内仍有追兵（meleeAny），继续向盒外/泉水方向拉远直到彻底脱战，
//      且 5 级打大野撤退线提至 30%，彻底实现 0 阵亡 0 回泉水！
// 第二十二版（2026-11-27 Gemini，按用户最新思路全面升级小鸡主动囤野 + 零阵亡）：
//   1) 出门（0:00 放出小鸡后）立刻派小鸡去野点盒外待命，0:51 起每分钟 :50~:53 连续拉野，囤满 3 波（拉满 2 次）自动切换下一个野点（I5 → F5 → W5 轮转）！
//   2) 小鸡自动避开远程野怪：若拉野掉血（血 < 62）立刻撤回泉水回血并自动切换下一个野点寻找近战野怪，确保小鸡绝不阵亡。
//   3) 英雄无鞋撤退线提至 22%（消除 v21 3:12 阵亡），且禁止 stackAway 跨图 3600 码去 P25（消除 v21 4:40 白跑 1 分钟）；
//      当小鸡已帮 F5 囤野时允许 5 级有鞋斧王直接去收割 F5 3 波中野！
// 第二十三版（2026-11-27 Gemini，融合用户大招斩杀 + 100% 近战检测安全小鸡囤野 + 4:35 极速鞋）：
//   1) 大招斩杀大野（用户提示）：6 级起大野怪（maxLife >= 750）血量 <= 245 且在 280 码内自动开大招（淘汰之刃）秒杀，
//      省 4~5s 普攻并白嫖 6 秒 +40% 移速/攻速加速转场！
//   2) 小鸡安全囤野升级：出静谧之鞋前（0:00~4:35）小鸡专心运大药/配件确保 4:35 极速鞋零阵亡；拿到静谧之鞋后（4:35~8:30）
//      小鸡先在 550 码开视野扫描该野点所有野怪，确认 100% 全近战（无远程野怪）才在 :50~:52.2 拉野，遇远程直接换点，彻底 0 阵亡！
// 第二十五版（2026-11-27 Gemini，v24 已验证小鸡满血 75 囤满 F5 三波 + 大招斩杀 4 次 + 0 阵亡，打通收割闭环冲刺 < 9:45 跳刀）：
//   1) 立刻收割小鸡囤好的 3 波 F5 近战中野：v24 小鸡 7:00 囤满 3 波 F5（+350 金），但 aiAxePickArea 一直只在 E5+B5↔I5 之间来回切、
//      从未去吃这 3 波野！现在 6 级+有鞋且 courierCampStacks[1] >= 2 时最高优先转场 P25 收割 F5 三波！
//   2) 第 1 瓶大药在 0:45 血 < 85% 时即优先提前买（1:10 送达，消除 1:13 没药空等 47s），且把第 2 瓶大药收紧至纯应急（< 30%），稳定 4:30 静谧之鞋。
//   3) 8:45 跳刀冲刺期禁止绕路看符（消除 v24 9:46 与 10:05 连续空看符白丢 25s）。
// 第二十六版（2026-11-27 Gemini，v25 创纪录 4:09 极速静谧之鞋 + 7:00 842 金，根治 8:47~12:47 卡死在 W5 大野 4 分钟的唯一 bug）：
//   1) P25 只清 F5 中野（含小鸡囤的 3 波 F5），清完 F5 立刻切回 I5 / E5+B5 三角区，绝不死磕 W5 3900 血大野（消除 4 分钟死循环）！
//   2) 小鸡只囤 F5 与 I5（不再囤 W5），保证每一波囤野都能被 6 级斧王 15 秒安全高效吃掉！
// 第二十七版（2026-11-27 Gemini，精准补齐最后 +250~400 金冲破 10:00 跳刀大关）：
//   1) 偶数分准点抢下路符（1:57/3:57/5:57/7:57）：此前只在 :35~:43 看符，早被电脑中单吃完！现在 E5+B5 清空且在奇数分 :56~:59 或偶数分 :00~:12
//      立刻 3 秒冲去下路符点，抢在电脑之前吃金币符（+100~140 金）与双倍/幻象/极速符！
//   2) 4 级有护甲+回血指环且血 >= 55% 时开放打 1 波 I5，消除 3:30 清完 E5+B5 后原地干等 30 秒。
//   3) 补全 F5 远程野怪白名单（森林巨魔祭司 nfsh/nfsp/nftr），彻底杜绝 v26 7:45 小鸡被 F5 巨魔点死导致跳刀无人送货！
// 第二十八版（2026-11-27 Gemini，集大成冲刺 < 9:45 跳刀）：
//   1) 严格遵守 5 级前不打大野 I5（v27 实测 4 级打 I5 血掉到 12% 回泉水丢 1 分钟），保留 v25 的 4:09 极速静谧之鞋开局！
//   2) 修复 v27 `preEvenRune`（:56 抢符）被 `sec >= 44.0f` 立刻取消的 bug，真正准点抢 2:00/4:00/6:00/8:00 下路符！
//   3) 停用地面 75 血小鸡主动进野区拉野（v26/v27 实测 75 血小鸡容错太低，阵亡即丢 1.5 分钟），小鸡专心泉水待命 15 秒极速送达静谧之鞋与跳刀；
//      叠加 6 级大招斩杀加速 + P25 纯 F5 中野兜底，稳定冲进 10:00 前跳刀！
// 第二十九版（2026-11-27 Gemini，v28 创纪录 3:49 静谧之鞋 + 10:00 1996 金 + 10:46 跳刀，修最后 3 处漏金直破 10:00！）：
//   1) 8:30 后跳刀冲刺期禁止跨图 3600 码去 F5（消除 v28 9:00 漏清 E5+B5 白跑 F5 丢 200 金），且 :00.5 刷新 campMem 仅跳过英雄真在封野盒里的野点。
//   2) 9:30~10:00 跳刀最后冲刺期关闭 :55.5 封野保护（消除 v28 9:55.6 被踢出 I5 剩 1 只怪白丢 15 秒）。
//   3) 修复 aiAxeSafeStand 在 E5/B5 128 码缝里贴边抖动（v28 6:58 停在 y=-4752 封死 7:00 E5 丢 110 金），精准对齐缝心 y=-4864！
// 第三十版（2026-11-27 Gemini，修复 v29 9:33~9:44 静谧之鞋在 400/420 码边界连续 12 次丢捡抖动丢 12 秒，冲刺 < 10:00 跳刀）：
//   1) 丢鞋距离收紧至 320 码、捡鞋安全距离放宽至 460 码，建立 140 码迟滞带，彻底根治丢鞋/捡鞋来回抖动！
// 第三十一版（2026-11-27 Gemini，强化 AOE 囤野爆发力 + 消除拉野后碎鞋，继续冲击 < 10:00 跳刀）：
//   1) E5+B5 与 I5 均开放 :39.0~:47.5 留野等囤（此前仅 E5+B5 且仅 :44.5 起，导致 v30 全场 10 分钟只囤了 3 次野），
//      充分利用反击螺旋 AOE 特性（2 波叠野清野速度几乎同 1 波、GPM 翻倍！）。
//   2) 整分拉野结束（:00.2 holdFight 开打前）立即放静谧之鞋到脚边，彻底消除 v30 5:00/7:56 拉野后穿鞋开打碎鞋 175 秒的问题！
//   3) 收紧「快打死不拉」门槛（仅剩余血量 <= 220 才不拉）并降低有鞋站位回血目标（I5 50% / E5+B5 40%），再压榨 25~35 秒！
// 第三十二版（2026-11-27 Gemini，根治转场 I5 绕南大 U 型弯白跑 1600 码/次 + 9:20 空等 40s）：
//   1) 转场 I5（phase==1 且 < :50）直奔野点南沿 (1650, -4300) 开打，不再先绕到 1350 码外的 (1653, -5336) 站位再折返，每趟省 5~6 秒（全局省 35~45 秒）！
//   2) 回退 v31 的 :39.0 长等囤野（实测白丢节奏）至 :44.5（最多等 3s），并解除 8:30 后禁止打 F5 的硬锁（仅要求 E5+B5 与 I5 均空且 < :36 才去 F5，消除 9:20 原地干等 40s）。
//   3) 缩短 holdFight 无进展超时（5s/3s → 3.5s/2s）与 phase==1 移动轮询（1000ms → 350ms），全程零拖泥带水！
// 第三十三版（2026-11-27 Gemini，根治 v32 7:36 撤退把静谧之鞋遗留 I5 长达 73 秒丢 1 分 49 秒）：
//   1) 低血撤退时若脚边 280 码内有丢下的静谧之鞋，一律先秒捡再撤（宁吃 1 下破 13s，绝不丢在野点 73 秒无回血无移速！）。
//   2) 第 2 瓶应急大药门槛收紧至 22%（保住 v28/v30 仅 1 瓶大药 3:49 极速静谧之鞋的节奏）。
//   3) 双野拉怪（dualStep==1）拉近至 190 码出手 + 450ms，确保 E5 100% 挂上仇恨跟到 B5 一起吃反击螺旋！
//
// 日志标签：[任务] → 托管信息面板「任务」页，[技巧] → 「技巧」页，[打野] → 「打野」页。
// 命令：-task axe 开始 / -task off 停止 / -task 查看状态。玩家一下指令就全部停手（aiStopAllAutomation）。

struct AiAxeBuy { uint32_t index; uint32_t gold; const char *type; const wchar_t *name; };
// 出门装（按顺序买，逐件确认入包）：圆盾(250) → 压制之刃/补刀斧(225) → 小鸡(120) = 595 金（剩 30 金）
static const AiAxeBuy kAiAxeOpening[] = {
    { 19, 250, "I051", L"圆盾" },
    { 13, 225, "I0HR", L"压制之刃（补刀斧）" },
    { 39, 120, "I05J", L"动物信使（小鸡）" },
    { 42, 110, "I05F", L"治疗药膏（大药）" },
};
// 后续装备（远程买进储藏处由小鸡送）：静谧之鞋三件（先护甲+回血，再速度之鞋合成）→ 跳刀（6.83d 实价 2250）
static const AiAxeBuy kAiAxeLater[] = {
    { 20,  200, nullptr, L"守护指环" },
    { 29,  350, nullptr, L"恢复指环" },
    { 35,  450, nullptr, L"速度之鞋" },
    { 30, 2250, "I04H",  L"科勒的匕首（跳刀）" },
};
static const int kAiAxeLaterCount = (int)(sizeof(kAiAxeLater) / sizeof(kAiAxeLater[0]));

// 打野区（近卫）：站位 + 野点出生点（第二个为 0,0 = 单野点）+ 最低等级
struct AiAxeArea {
    const wchar_t *name;
    float standX, standY;        // 站位（两个封野盒之间，不封野）
    float campX[2], campY[2];    // 野点出生点（第二个 0,0 = 单野点）
    float pullX, pullY;          // :50 打完往这里跑，把野怪拉出封野盒（整分刷新）
    int minLevel;
};
static const AiAxeArea kAiAxeAreas[] = {
    // E5 盒 x 2592~3744 y -4800~-3328，B5 盒 x 2272~3776 y -6080~-4928：中间的缝 y -4928~-4800
    // 拉野点 (3952, -4624)：E5 的开口出口（war3hook_ai_camp_routes.inl，出盒 ≥ 200、离别的盒 ≥ 300）。
    // 原来的 (2050, -4864) 在 I5 盒里（x 1056~2368 y -5216~-3744）：每次在 E5+B5 拉野，整分时英雄带着野怪站在 I5 盒里，I5 永远不刷
    { L"右下双野（E5 + B5）", 2950.0f, -4864.0f, { 3072.0f, 2960.0f }, { -3712.0f, -5008.0f }, 3952.0f, -4624.0f, 1 },
    // F5 盒 x -1024~192 y -3808~-2752：v26 只打安全的 F5 中野（收割小鸡囤的 3 波），绝不碰 3900 血 W5 死循环陷阱！
    { L"P25 中野（F5）", -532.0f, -4032.0f, { -416.0f, 0.0f }, { -3584.0f, 0.0f }, -200.0f, -4400.0f, 5 },
    // I5 盒 x 1056~2368 y -5216~-3744：站位 (1653, -5336) 在盒外，3 级有鞋或 5 级起衔接清野
    { L"中下野点（I5）", 1653.0f, -5336.0f, { 1584.0f, 0.0f }, { -3984.0f, 0.0f }, 1653.0f, -5600.0f, 3 },
};
static const int kAiAxeAreaCount = (int)(sizeof(kAiAxeAreas) / sizeof(kAiAxeAreas[0]));
static const float kAiAxeRuneLookX = 2460.0f, kAiAxeRuneLookY = -2645.0f;   // 示范里看下路符的位置

struct AiAxeState {
    bool active = false;
    int phase = 0;              // 0 出门买装 1 去打野区 2 打野 3 回泉水 4 看符
    int openingIdx = 0, laterIdx = 0;
    bool openBuyPending = false;
    uint32_t openGoldBefore = 0;
    ULONGLONG openBuyAt = 0;
    int openBuyTries = 0;
    bool courierPlaced = false;
    uint32_t courier = 0;
    int courierStage = 0;       // 0 空闲 1 待取(h0BV) 2 待送(h085) 3 运送中
    ULONGLONG courierNext = 0;
    int courierTries = 0;
    int courierStackStep = 0;   // v22 小鸡主动囤野：0 空闲 1 去盒外待命 2 贴近野点拉仇恨 3 拉出盒外
    int courierStackMinute = -1;
    int courierCampIdx = 0;     // 0=I5, 1=F5, 2=W5
    int courierCampStacks[3] = { 0, 0, 0 };   // 每个野点已拉次数（拉 2 次 = 3 波后自动换点）
    float courierPullStartHp = 75.0f;
    ULONGLONG courierStackNext = 0;
    bool stashHasItems = false;
    bool buyPending = false;
    bool buyPendingSalve = false;
    // 小鸡的圣殿指环（Gemini dota-683d-courier-basilius-stack.md）：0 没买 1 买了艺人面罩 2 两件都进储藏处 3 小鸡拿到合成好的指环
    int basiliusStep = 0;
    int courierPullMeasured = -1;   // 这一分钟已经量过「切换指环后有几只野怪追出来」
    // 切换指环那一刻小鸡看得见的野点野怪（句柄 + 位置），1.5s 后比对谁动了 = 被拉到仇恨
    uint32_t ringSnapH[8] = {};
    float ringSnapX[8] = {}, ringSnapY[8] = {};
    int ringSnapN = 0;
    ULONGLONG ringCheckAt = 0;
    uint32_t ringTypeBefore = 0;
    int ringSwitchMinute = -1;
    // 静谧之鞋借给小鸡回血（2026-11-28 用户：小鸡血量降低时把静谧鞋给它，回满后还给英雄）
    bool tranqOnCourier = false;   // 鞋在小鸡身上
    bool courierHealing = false;   // 小鸡正在来接鞋 / 带鞋回血 / 送回鞋（期间不去囤野）
    ULONGLONG tranqLendAt = 0, courierHealOrderAt = 0;
    // 小鸡切换指环后直线逃离（离野点出生点 1300 的反方向点），3s 后再回林子
    float courierFleeX = 0.0f, courierFleeY = 0.0f;
    // 小鸡状态追踪（2026-11-28 用户：小鸡是在运送过程中死的还是拉野时死的？）
    float courierLastHp = 0.0f, courierLastX = 0.0f, courierLastY = 0.0f;
    ULONGLONG courierHurtLogAt = 0;
    bool courierWasLow = false;
    bool courierPaused = false;   // 送货途中英雄在打野：小鸡停在 1100 码外等，打完再送
    // 英雄 :50 拉野每个野点的结果（整分后评估）：封野盒序号、有没有拉到仇恨、用的出手秒数
    int pullBox[2] = { -1, -1 };
    bool pullAggroOk[2] = { false, false };
    float pullHitUsed[2] = { 0.0f, 0.0f };
    ULONGLONG pullEvalAt = 0;
    float pullEvalSec = 0.0f;
    ULONGLONG courierFleeUntil = 0;
    int ringDiagHome = -1;         // 诊断：切换时野点出生点 250 内实际有几只（含看不见的）
    float ringDiagCampX = 0.0f, ringDiagCampY = 0.0f;     // 这一分钟真的切换过指环（没切换就不算囤了一次）   // 切换前指环形态（I067 / I06A），1.5s 后对比：变了 = 小鸡的 useslot 真的生效了
    ULONGLONG heroStillSince = 0;   // 英雄原地不动的起点（卡死诊断）
    float heroStillX = 0.0f, heroStillY = 0.0f;
    bool buyPendingBasilius = false;
    uint32_t buyGoldBefore = 0;
    uint32_t buyExpectedCost = 0;
    ULONGLONG buyPendingAt = 0;
    int salvesBought = 0;
    bool firstRuneDone = false;
    int area = 0;
    bool areaTreesCut[8] = {};
    bool cutting = false;
    int pullMinute = -1;        // 这一分钟已经拉过野
    int pullStep = 0;           // :48~:00 拉野：0 没在拉 1 拉 A 2 拉 B 3 往外跑并等整分刷新
    int pullSingleK = -1;       // 单拉时的野点下标（0/1），双拉 = -1
    uint32_t pullTarget = 0;
    float pullTargetHp = 0.0f;
    ULONGLONG pullStepAt = 0;
    ULONGLONG pullAt = 0;
    // 双野同拉同打（砍开树后把相邻两个野点拉到中间一起吃反击螺旋）
    int dualStep = 0;           // 0 未进行 1 去拉 A 2 去拉 B 汇合到中间
    int dualDoneMinute = -1;
    ULONGLONG dualStepAt = 0;
    int dualFirst = 0;          // 先拉哪个野点（离汇合点远的先拉，2026-11-27 用户：要掌握拉野顺序）
    // 汇合后 hold 住吃反击螺旋（2026-11-27 用户：两边双野一起拉过来 hold 住，用 E）
    bool holdFight = false;
    // 囤 I5 不打（2026-11-27 用户：任何时候都可以囤野，只是到了 5 级才去打囤的野）
    bool stackAway = false;
    int stackAwayMinute = -1;
    int stackFromArea = 0;
    int losHoldMinute = -1;     // 这一分钟已经在 I5 卡视野点 hold 过
    float holdX = 0.0f, holdY = 0.0f;
    ULONGLONG holdFightAt = 0, holdFightOrderAt = 0, holdNoMeleeSince = 0;
    bool resting = false;
    int lastAlive[2] = { -1, -1 };
    float lastHeroHp = 0.0f;
    ULONGLONG lastHurtAt = 0;
    ULONGLONG salveUsedAt = 0;
    ULONGLONG lastNeutralHurtAt = 0;
    uint32_t trackedNeutral[12] = {};
    float trackedNeutralHp[12] = {};
    int trackedNeutralCount = 0;
    ULONGLONG nextOrder = 0, nextBuy = 0, nextLog = 0, nextPick = 0, stepAt = 0, phaseAt = 0;
    ULONGLONG tranqDropAt = 0;
    ULONGLONG tranqPickStartAt = 0;
    ULONGLONG tranqNearSince = 0;
    uint32_t target = 0;
    // 静谧之鞋
    uint32_t tranqType = 0;
    uint32_t preTypes[6] = {};
    bool watchTranq = false;
    ULONGLONG courierHomeLogAt = 0;    // 「叫小鸡回泉水」日志节流
    ULONGLONG nextMarkScan = 0;        // 下次扫身边标记树的时刻
    ULONGLONG nextBoxLog = 0;          // 「出盒不封野」日志节流
    int holdMinute = -1;               // 整分前贴盒边原地保持（hold）的那一分钟
    ULONGLONG holdReissueAt = 0;
    bool tranqMissLogged = false;      // 本次丢鞋已打过「附近地上物品」诊断
    uint32_t groundTranqType = 0;      // 地上找到的鞋的 ID（日志去重）
    ULONGLONG tranqLastSeen = 0;       // 最后一次在地上看到鞋
    ULONGLONG watchUntil = 0;
    bool tranqOnGround = false;
    float tranqX = 0, tranqY = 0;
    uint32_t tranqObj1 = 0, tranqObj2 = 0;
    // 幻象控制（6.83d 幻象符持续 75s，近战承伤 200%，双幻象分别拉英雄不在区的野点囤野）
    struct IlluSlot {
        uint32_t handle = 0;
        ULONGLONG seenAt = 0;
        int campIdx = -1;       // 分配的目标野点（0=I5, 1=F5, 2=W5, 3=E5, 4=B5）
        int step = 0;           // 0 待分配 / 协战；1 去盒外待命；2 :50~:53 攻击拉仇恨；3 拉出封野盒等整分
        int pullMinute = -1;
        bool aggroed = false;
    };
    IlluSlot illu[2];
    ULONGLONG nextIlluOrder = 0;
    // 统计 / 看符 / 效率排行
    int campsCleared = 0;
    bool blinkReported = false;
    bool blinkAnnounced = false;
    bool salveInStash = false;
    bool rankRecorded = false;
    float blinkBuyClock = -1.0f;
    int heroDeaths = 0;
    int courierDeaths = 0;
    bool wasHeroDead = false;
    ULONGLONG idleMs = 0;
    ULONGLONG lastStatsAt = 0;
    float lastStatsX = 0.0f, lastStatsY = 0.0f;
    int doublePullCount = 0;
    int triplePullCount = 0;
    int runeCounts[8] = {};
    int lastStackMinute = -1;
    int stacksInMinute = 0;
    int runeMinute = -1;
    int lastRespawnMinute = -1;
    float runeSeenX = 0.0f, runeSeenY = 0.0f;
    std::unordered_map<int, int> campMem;   // 野点下标 → 最后一次可信的存活数（看不见时沿用）
    uint32_t runeSeenType = 0;
};
static AiAxeState g_aiAxe;
static std::atomic<int> g_aiAxeReq{ -1 };   // 聊天线程写：1 开始 / 0 停止 / 2 状态

static void aiAxeFountain(uint8_t team, float *x, float *y)
{
    *x = (team == 2) ? 6900.0f : -6900.0f;
    *y = (team == 2) ? 6450.0f : -6750.0f;
}

static void aiAxeLog(const wchar_t *tag, const wchar_t *fmt, ...)
{
    wchar_t buf[400];
    va_list ap;
    va_start(ap, fmt);
    vswprintf_s(buf, fmt, ap);
    va_end(ap);
    WriteAsyncLogTo(aiLogPath(), L"🪓 %ls %ls", tag, buf);
}

// 点在哪个封野盒里（外扩 margin），没有返回 nullptr
static const AiStackCampRoutes *aiAxeBoxAt(float x, float y, float margin)
{
    for (const AiStackCampRoutes &e : kAiStackCampRoutes)
        if (x >= e.minX - margin && x <= e.maxX + margin && y >= e.minY - margin && y <= e.maxY + margin) return &e;
    return nullptr;
}

// ---- 每个野点的拉野出手时间（2026-11-28 用户：拉野失败下一次换时间点 51 → 52 → 53，成功一次就记下来，不同野点时间点可能不一样）----
// 按封野盒序号（kAiStackCampRoutes / kAiCampBoxNames：Q4 U4 I5 O5 A5 B5 C5 E5 D5 F5 Z5 W5）存，写到 hook.dll 同目录 pull_timing.txt，跨局保留
// 石头人（泥土傀儡 n026，魔免：圣殿指环拉不动）出现在哪些野点（封野盒序号）。看得见的才记（memory ai-no-invisible-info）
static bool g_aiGolemCamp[12];
static ULONGLONG g_aiGolemScanAt = 0;
static float g_aiPullHit[12];
static bool g_aiPullLocked[12];
static bool g_aiPullTimingLoaded = false;

static int aiAxeBoxIndexAt(float x, float y)
{
    const AiStackCampRoutes *bx = aiAxeBoxAt(x, y, 0.0f);
    return bx ? (int)(bx - kAiStackCampRoutes) : -1;
}

static const wchar_t *aiAxeBoxName(int idx)
{
    return (idx >= 0 && idx < 12) ? kAiCampBoxNames[idx] : L"?";
}

// 每 2s 扫一次看得见的石头人，记到它所在 / 最近的野点；野点出生点看得见且没有石头人就清掉记录
static void aiAxeScanGolems(ULONGLONG now)
{
    if (now < g_aiGolemScanAt) return;
    g_aiGolemScanAt = now + 2000;
    bool seen[12] = {};
    float gx[12] = {}, gy[12] = {};
    std::vector<uint32_t> cand;
    {
        std::lock_guard<std::mutex> lock(g_aiUnitMutex);
        for (const auto &kv : g_aiUnits) if (kv.second.typeId == AI_FC("n026")) cand.push_back(kv.second.handle);
    }
    for (uint32_t h : cand) {
        float hp = 0.0f, ux = 0.0f, uy = 0.0f; bool vis = false;
        if (!aiQueryLife(h, &hp) || hp <= 0.405f || !aiQueryPosition(h, &ux, &uy)) continue;
        if (!aiCheckUnitVisibleToLocal(h, &vis) || !vis) continue;
        // 只认站在出生点 350 内的（被拉着走的石头人会路过别的野点，实测 E5 的石头人被记成 B5）
        int best = -1; float bd = 350.0f;
        for (int i = 0; i < 12; ++i) {
            const float d = aiDist(ux, uy, kAiStackCampRoutes[i].spawnX, kAiStackCampRoutes[i].spawnY);
            if (d < bd) { bd = d; best = i; }
        }
        if (best >= 0) { seen[best] = true; gx[best] = ux; gy[best] = uy; }
    }
    for (int i = 0; i < 12; ++i) {
        if (seen[i] && !g_aiGolemCamp[i]) {
            g_aiGolemCamp[i] = true;
            aiMarkSay(kAiMsgInfo, L"[探寻] %ls 有石头人（%.0f, %.0f）：小鸡避开，英雄优先去清", kAiCampBoxNames[i], gx[i], gy[i]);
            aiAxeLog(L"[探寻]", L"%ls 有石头人 (%.0f, %.0f)", kAiCampBoxNames[i], gx[i], gy[i]);
        } else if (!seen[i] && g_aiGolemCamp[i] && aiPointVisible(kAiStackCampRoutes[i].spawnX, kAiStackCampRoutes[i].spawnY)) {
            g_aiGolemCamp[i] = false;
            aiAxeLog(L"[探寻]", L"%ls 的石头人没了（看得见出生点、没有石头人）", kAiCampBoxNames[i]);
        }
    }
}

static void aiAxePullTimingSave()
{
    const std::wstring path = aiMarkSiblingPath(L"pull_timing.txt");
    FILE *f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"w, ccs=UTF-8") != 0 || !f) return;
    fwprintf(f, L"# 斧王打野每个野点的拉野出手秒数（:xx），locked=1 表示实测拉成功过、固定不再变\n");
    for (int i = 0; i < 12; ++i) fwprintf(f, L"%ls %.1f %d\n", kAiCampBoxNames[i], g_aiPullHit[i], g_aiPullLocked[i] ? 1 : 0);
    fclose(f);
}

static void aiAxePullTimingLoad()
{
    if (g_aiPullTimingLoaded) return;
    g_aiPullTimingLoaded = true;
    for (int i = 0; i < 12; ++i) { g_aiPullHit[i] = 51.0f; g_aiPullLocked[i] = false; }
    const std::wstring path = aiMarkSiblingPath(L"pull_timing.txt");
    FILE *f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"r, ccs=UTF-8") != 0 || !f) return;
    wchar_t line[128];
    while (fgetws(line, 128, f)) {
        wchar_t name[16] = {};
        float hit = 0.0f;
        int locked = 0;
        if (line[0] == L'#' || swscanf_s(line, L"%15ls %f %d", name, (unsigned)_countof(name), &hit, &locked) != 3) continue;
        for (int i = 0; i < 12; ++i) {
            if (wcscmp(name, kAiCampBoxNames[i]) == 0 && hit >= 49.0f && hit <= 54.0f) { g_aiPullHit[i] = hit; g_aiPullLocked[i] = locked != 0; }
        }
    }
    fclose(f);
}

// 站位在封野盒里就挪到最近的盒边外 120（最多挪 4 次，盒子可能挨着）
static void aiAxeSafeStand(float *x, float *y)
{
    // v29：若在 E5/B5 两盒交界附近，直接精准落到 128 码安全缝中心 y=-4864（绝不贴到 -4752 封死 E5！）
    if (*x >= 2400.0f && *x <= 3750.0f && *y >= -4980.0f && *y <= -4720.0f) {
        *y = -4864.0f;
        return;
    }
    for (int k = 0; k < 4; ++k) {
        const AiStackCampRoutes *e = aiAxeBoxAt(*x, *y, 60.0f);
        if (!e) return;
        const float dl = *x - e->minX, dr = e->maxX - *x, db = *y - e->minY, dt = e->maxY - *y;
        const float m = (std::min)((std::min)(dl, dr), (std::min)(db, dt));
        if (m == dl) *x = e->minX - 120.0f;
        else if (m == dr) *x = e->maxX + 120.0f;
        else if (m == db) *y = e->minY - 120.0f;
        else *y = e->maxY + 120.0f;
    }
}

// 区里两个野点在 g_aiCamps 里的下标（没学到 = -1）
static void aiAxeAreaCamps(int area, int out[2])
{
    const AiAxeArea &A = kAiAxeAreas[area];
    for (int i = 0; i < 2; ++i)
        out[i] = (A.campX[i] == 0.0f && A.campY[i] == 0.0f) ? -1 : aiNearestCamp(A.campX[i], A.campY[i], false, 500.0f);
}

// 野点存活数（防看不见时误判空）：2026-11-27 实测野点离开视野后 g_aiCamps.alive 会变 0 ——
// 3:47 站在看不见两个野点的地方，:47.5 算成「没活的」没囤野；8:22 囤的 2 只还活着，却当成清空了去看符、换区把它们丢下。
// 现在：数到 > 0 就记下；数到 0 且野点中心看得见才信是空的；看不见就沿用上次记的数
static int aiAxeCampAlive(int idx)
{
    if (idx < 0 || idx >= (int)g_aiCamps.size()) return 0;
    const AiCamp &cp = g_aiCamps[idx];
    if (cp.alive > 0) { g_aiAxe.campMem[idx] = cp.alive; return cp.alive; }
    if (aiPointVisible(cp.x, cp.y)) { g_aiAxe.campMem[idx] = 0; return 0; }
    auto it = g_aiAxe.campMem.find(idx);
    return it == g_aiAxe.campMem.end() ? 0 : it->second;
}

static int aiAxeAreaAlive(int area)
{
    int ci[2];
    aiAxeAreaCamps(area, ci);
    int n = 0;
    for (int i = 0; i < 2; ++i) n += aiAxeCampAlive(ci[i]) > 0 ? 1 : 0;
    return n;
}

static bool aiAxeAreaAllowed(int area, const AiHeroCtx &c, bool hasTranq)
{
    // 小鸡带圣殿指环在囤 F5（还没囤满 2 次）时英雄不去打 F5，留给小鸡囤（2026-11-28 实测英雄 9:20 把 F5 清了，小鸡没野可拉）
    // 小鸡正在囤的那个野点（F5 = 区 1 / I5 = 区 2）英雄先不去打；石头人野点小鸡会自动换掉，英雄照常去清
    if (g_aiAxe.basiliusStep == 3 && aiLocalGold() < 1700) {
        const int k = g_aiAxe.courierCampIdx;
        if (((area == 1 && k == 0) || (area == 2 && k == 1)) && g_aiAxe.courierCampStacks[k] < 2) return false;
    }
    if (c.level < kAiAxeAreas[area].minLevel) return false;
    // 严格遵守规则：5 级或有静谧之鞋才打大野 I5（v27 实测 4 级打 I5 血掉到 12% 回泉水丢 1 分钟）
    if (area == 2 && c.level < 5 && !hasTranq) return false;
    return true;
}

// 选区（v15）：当前区还有活野点就不换；否则优先走近卫高频三角区 E5+B5 ↔ I5（间距仅 1400 码，紧邻下路符），
// 避免 5 级刚到就跨半张图 3600 码去 P25 啃 W5 大野（v14 实测在 W5 卡死 2 分钟、来回跑图丢 1 分钟）。
static int aiAxePickArea(const AiHeroCtx &c, bool hasTranq, float sec)
{
    // 有石头人的野点英雄优先去清（2026-11-28 用户：如果是石头人优先让英雄清理）。F5 盒 = 区 1，I5 盒 = 区 2
    {
        static const int kBoxArea[12] = { -1, -1, 2, -1, -1, 0, -1, 0, -1, 1, -1, -1 };   // Q4 U4 I5 O5 A5 B5 C5 E5 D5 F5 Z5 W5
        for (int i = 0; i < 12; ++i) {
            const int ar = kBoxArea[i];
            if (ar < 0 || !g_aiGolemCamp[i] || ar == g_aiAxe.area) continue;
            if (!aiAxeAreaAllowed(ar, c, hasTranq) || aiAxeAreaAlive(ar) <= 0) continue;
            if (aiAxeAreaAllowed(g_aiAxe.area, c, hasTranq) && aiAxeAreaAlive(g_aiAxe.area) > 0) continue;   // 手上这区先打完
            aiAxeLog(L"[打野]", L"%ls 有石头人，英雄去清", kAiCampBoxNames[i]);
            return ar;
        }
    }
    // 小鸡已经在这个野点囤了 >= 2 次（>= 3 波）：英雄必须去清（2026-11-28 用户：拉了三波野或以上你必须去清理）。F5 = 区 1，I5 = 区 2
    if (g_aiAxe.basiliusStep == 3) {
        static const int kStackArea[2] = { 1, 2 };
        for (int k = 0; k < 2; ++k) {
            const int ar = kStackArea[k];
            if (g_aiAxe.courierCampStacks[k] >= 2 && ar != g_aiAxe.area && aiAxeAreaAllowed(ar, c, hasTranq) && aiAxeAreaAlive(ar) > 0
                && !(aiAxeAreaAllowed(g_aiAxe.area, c, hasTranq) && aiAxeAreaAlive(g_aiAxe.area) > 0 && g_aiAxe.area != 0)) {
                aiAxeLog(L"[打野]", L"%ls 已囤 %d 次（%d 波以上），去清", kAiAxeAreas[ar].name, g_aiAxe.courierCampStacks[k], g_aiAxe.courierCampStacks[k] + 1);
                return ar;
            }
        }
    }
    if (aiAxeAreaAllowed(g_aiAxe.area, c, hasTranq) && aiAxeAreaAlive(g_aiAxe.area) > 0) return g_aiAxe.area;
    // :46.5 以后当前区空了不再换区（原地等 :00 刷新）；:42~:46.5 只允许去近邻三角区（E5+B5 ↔ I5，3.5s 走到还能 :51 囤野）
    if (sec >= 46.5f && aiAxeAreaAllowed(g_aiAxe.area, c, hasTranq)) return g_aiAxe.area;

    // 5 级有鞋：I5 囤了 >= 5 只（两波以上）优先去收割
    if (c.level >= 5 && hasTranq) {
        int i5[2];
        aiAxeAreaCamps(2, i5);
        if (aiAxeCampAlive(i5[0]) >= 5) return 2;
    }
    // v26：小鸡在 F5（kCC[0]）囤满 3 波近战中野（+350 金！）且 6 级+有鞋：最高优先去 P25 收割 F5 三波，吃完立刻回三角区！
    if (c.level >= 6 && hasTranq && g_aiAxe.courierCampStacks[0] >= 2 && sec < 40.0f) return 1;

    // 三角区闭环：E5+B5(0) 清空 → 有活 I5(2) 立刻去 I5（仅 1400 码）；I5(2) 清空 → 有活 E5+B5(0) 立刻回 E5+B5；
    // 只有 E5+B5 和 I5 都空了（或已在 I5 且 E5+B5 空、时间 < :35 且 6 级+有鞋）才去 P25(1)！
    if (g_aiAxe.area == 0 && aiAxeAreaAllowed(2, c, hasTranq) && aiAxeAreaAlive(2) > 0) return 2;
    if (g_aiAxe.area == 2 && aiAxeAreaAllowed(0, c, hasTranq) && aiAxeAreaAlive(0) > 0) return 0;
    if (sec >= 42.0f && aiAxeAreaAllowed(g_aiAxe.area, c, hasTranq)) return g_aiAxe.area;
    if (g_aiAxe.area == 1) {
        if (aiAxeAreaAllowed(2, c, hasTranq) && aiAxeAreaAlive(2) > 0) return 2;
        if (aiAxeAreaAllowed(0, c, hasTranq) && aiAxeAreaAlive(0) > 0) return 0;
    }

    // 兜底：按「活野点数 / 跑图代价」挑最佳区（P25 需 6 级有鞋或小鸡已为 F5 囤野且 5 级有鞋，且 < :35 才跨图去）
    int best = g_aiAxe.area;
    float bestScore = -1.0f;
    const float speed = hasTranq ? 390.0f : 300.0f;
    for (int i = 0; i < kAiAxeAreaCount; ++i) {
        if (!aiAxeAreaAllowed(i, c, hasTranq)) continue;
        const bool f5Stacked = (g_aiAxe.courierCampStacks[0] >= 1 && c.level >= 5 && hasTranq);
        if (i == 1 && !f5Stacked && (c.level < 6 || !hasTranq || sec >= (c.level >= 7 ? 42.0f : 35.0f))) continue;
        if (i == 1 && sec >= (c.level >= 7 ? 42.0f : 36.0f)) continue;
        const int alive = aiAxeAreaAlive(i);
        if (alive <= 0) continue;
        const float d = aiDist(c.x, c.y, kAiAxeAreas[i].standX, kAiAxeAreas[i].standY);
        const float walkSec = d / speed;
        if (sec + walkSec > 46.0f) continue;
        const float score = (float)alive * 100.0f - walkSec * 8.0f;
        if (score > bestScore) { bestScore = score; best = i; }
    }
    return best;
}

// 拉野最短路径上要随时砍掉的树（2026-11-26 用户在游戏里 -mark 标记：「已标记所有阻挡最短路径拉野的树，天灾可能多标记了一些」）。
// 砍树是为了不挡英雄走最短路径，不一定非得是这一棵——但按用户标记的位置砍最稳。
// 按位置判断阵营：x + y < 0 是近卫，否则天灾（和 aiTreeMarkTeam 同一规则）。按位置匹配（48 码内的活树），不依赖对象 ID。
struct AiAxeKeyTree { float x, y; };
static const AiAxeKeyTree kAiAxeKeyTrees[] = {
    // 近卫
    {  -768.0f, -4288.0f },   // P25 双野（F5 + W5）之间
    {  -704.0f, -4160.0f },   // P25 双野之间
    {  3008.0f, -4864.0f },   // E5 + B5 之间的缺口（T6）
    // 天灾
    {    64.0f,  3328.0f },
    {   -64.0f,  3264.0f },
    {   -64.0f,  3392.0f },
    {    64.0f,  3456.0f },
    {     0.0f,  3136.0f },
    {   128.0f,  3200.0f },
    {  -576.0f,  3008.0f },
    {  -576.0f,  3136.0f },
    {  -448.0f,  3136.0f },
};
static uint8_t aiAxeTeamByPos(float x, float y) { return (x + y < 0.0f) ? 1 : 2; }

// 身边 600 码内有长回来的关键树（上表 + tree_marks.txt 里新标的）就砍掉，一次一棵；
// 用户：「只要树重新长起来，你靠近时就必须把它砍掉」。只扫英雄身边 650 码（全图扫太重），复用 -mark cut 的进度机。
// aheadOnly：走路途中只砍「前面」的树（树离目的地比英雄近），不回头砍身后的
static bool aiAxeCutNearMarkedTree(float hx, float hy, bool aheadOnly = false, float gx = 0.0f, float gy = 0.0f)
{
    uint8_t team = resolveLocalPlayerTeam();
    if (team != 1 && team != 2) team = aiAxeTeamByPos(hx, hy);
    std::vector<AiAxeKeyTree> pts;
    for (const AiAxeKeyTree &k : kAiAxeKeyTrees)
        if (aiAxeTeamByPos(k.x, k.y) == team) pts.push_back(k);
    aiLoadTreeMarks();
    for (const AiTreeMark &m : g_aiTreeMarks) {
        if (aiTreeMarkTeam(m) != team) continue;
        bool dup = false;
        for (const AiAxeKeyTree &k : pts) if (aiDist(k.x, k.y, m.x, m.y) < 48.0f) { dup = true; break; }
        if (!dup) pts.push_back({ m.x, m.y });
    }
    bool anyNear = false;
    for (const AiAxeKeyTree &k : pts) if (aiDist(hx, hy, k.x, k.y) <= 600.0f) { anyNear = true; break; }
    if (!anyNear) return false;

    std::vector<AiTreeState> nearMarks;
    if (!aiScanTreesAround(hx, hy, 650.0f, nearMarks, false, false)) return false;
    const AiTreeState *best = nullptr;
    float bestD = 1e9f;
    for (const AiAxeKeyTree &k : pts) {
        const float d = aiDist(hx, hy, k.x, k.y);
        if (d > 600.0f || d >= bestD) continue;
        if (aheadOnly && aiDist(k.x, k.y, gx, gy) >= aiDist(hx, hy, gx, gy)) continue;
        for (const AiTreeState &t : nearMarks) {
            if (!t.alive || t.obj1 == 0 || aiDist(t.x, t.y, k.x, k.y) > 48.0f) continue;
            best = &t; bestD = d;
            break;
        }
    }
    if (!best) return false;
    AiTreeMark m;
    m.obj1 = best->obj1; m.obj2 = best->obj2; m.x = best->x; m.y = best->y; m.team = team;
    g_aiMarkCut = AiMarkCut{};
    g_aiMarkCut.active = true;
    g_aiMarkCut.queue.push_back(m);
    aiAxeLog(L"[技巧]", L"关键树长回来了 (%.0f, %.0f，距 %.0f)：砍掉，不挡最短路径 / 双野", best->x, best->y, bestD);
    return true;
}

// 直接按坐标用补刀斧砍开双野通道树（不依赖 tree_marks.txt）
static bool aiAxeStartCutTrees(int area, const AiInventory &inv)
{
    if (aiHasItemTag(inv, AI_ITEM_QUELLING) < 0) return false;
    // （原来这里 aiStartMarkCut(2) 会砍全图离英雄最近的 2 棵标记树，可能跑很远；标记树改由 aiAxeCutNearMarkedTree 只砍身边的）

    struct TreeTarget { float x, y; };
    static const TreeTarget kArea0Trees[] = { { 3008.0f, -4864.0f }, { 3136.0f, -4224.0f } };
    // P25：原来砍 (-512, -3904)，紧贴 F5 最好的卡视野树 ATtr(-512, -3840)（Gemini dota-683d-sentinel-camp-los-points.md：差 64 码，
    // 扫描半径会误砍）→ 改砍用户标记的 P25 缝树 (-768, -4288)
    static const TreeTarget kArea1Trees[] = { { -768.0f, -4288.0f }, { -704.0f, -4160.0f } };
    const TreeTarget *targets = nullptr;
    int count = 0;
    if (area == 0) { targets = kArea0Trees; count = 2; }
    else if (area == 1) { targets = kArea1Trees; count = 2; }
    else return false;

    std::vector<AiTreeMark> q;
    for (int i = 0; i < count; ++i) {
        std::vector<AiTreeState> nearTrees;
        if (!aiScanTreesAround(targets[i].x, targets[i].y, 80.0f, nearTrees, false, false)) continue;
        const AiTreeState *best = nullptr;
        float bestD = 1e9f;
        for (const AiTreeState &t : nearTrees) {
            if (!t.alive || t.obj1 == 0) continue;
            const float d = aiDist(targets[i].x, targets[i].y, t.x, t.y);
            if (d < bestD) { best = &t; bestD = d; }
        }
        if (best) {
            AiTreeMark m;
            m.obj1 = best->obj1;
            m.obj2 = best->obj2;
            m.x = best->x;
            m.y = best->y;
            m.team = 1;
            q.push_back(m);
        }
    }
    if (q.empty()) return false;
    g_aiMarkCut = AiMarkCut{};
    g_aiMarkCut.active = true;
    g_aiMarkCut.queue = q;
    aiAxeLog(L"[技巧]", L"开树：用补刀斧直砍 %zu 棵双野通道树", q.size());
    return true;
}

static void aiAxeStart(ULONGLONG now)
{
    AiHeroCtx c;
    if (!aiBuildCtx(c)) { aiMarkSay(kAiMsgErr, L"[任务] 斧王打野：英雄不可用"); return; }
    if (c.heroType != AI_FC("Opgh")) {
        aiMarkSay(kAiMsgErr, L"[任务] 斧王打野：当前英雄 %hs 不是斧王（Opgh）", codeToString(c.heroType).c_str());
        return;
    }
    if (!aiIsHostingEnabled()) { aiMarkSay(kAiMsgErr, L"[任务] 斧王打野：先 /ai on 开启托管"); return; }
    uint8_t team = resolveLocalPlayerTeam();
    if (team != 1 && team != 2) team = (c.x + c.y < 0.0f) ? 1 : 2;
    if (team != 1) { aiMarkSay(kAiMsgErr, L"[任务] 斧王打野：目前只有近卫的示范数据（打野区 / 站位），天灾还不能用"); return; }
    g_aiAxe = AiAxeState{};
    g_aiAxe.active = true;
    g_aiAxe.phaseAt = now;
    // 打野加点：1 级反击螺旋（3），2 级狂战士之吼（1），3 级 2 级螺旋，5 级 3 级螺旋，大招能学就学
    // 2026-11-27 用户：「学一个 2 技能给一个野怪点灯」→ 3 级点 1 级战斗饥渴（W），拉双野时远程点 B5 的怪拉仇恨
    // 2026-11-28 用户：「取消加 2 技能，主加 3 技能」→ 全程 "314"（主反击螺旋 3、副狂战士之吼 1、有大点大 4，不学 2 技能）
    strncpy_s(g_aiAutoLearnOrder, "314", _TRUNCATE);
    g_aiAutoLearn = true;
    // 2026-11-28 用户：「把 [任务] 描述改为 [策略]，并且把你所有用到的打野策略都显示出来；如果小鸡不用拉野可以不用显示」
    static const wchar_t *const kAxeStrategies[] = {
        L"[策略] 斧王打野开始（v50 = v43 冠军 + 不学 2 技能 + 小鸡防穿野），目标 10:00 内出跳刀。用到的打野策略：",
        L"[策略] 1 出门：圆盾 + 补刀斧 + 小鸡，0:00 抢下路金币符",
        L"[策略] 2 出装：守护指环 → 恢复指环 → 速度之鞋（合静谧之鞋）→ 跳刀；大药最多 1 瓶",
        L"[策略] 3 加点：主加反击螺旋（3）、副狂战士之吼（1）、有大点大（4），不学战斗饥渴（2）",
        L"[策略] 4 双野：E5+B5 先拉远的再拉近的，带回中心 hold 开吼吃螺旋；P25 5 级起双野",
        L"[策略] 5 拉野：:50~:53 出手（每点自适应，失败推后 1s，成功固定），拉出封野盒；整分不站盒内",
        L"[策略] 6 看符：奇数分 :51 去下路符点等刷符（9:00 后专注攒跳刀）；残血远离野怪顺路看符",
        L"[策略] 7 幻象符：两个幻象分别派去囤英雄不在区的野点（:50~:53 攻击拉出盒），赶不到则跟英雄协战",
        L"[策略] 8 回血：大药生效中不回泉水；静谧之鞋打架前放地上、脱战无怪后再捡防破鞋",
        L"[策略] 9 仇恨：拉野一定攻击拉仇恨（看不见就 A 地进野点），光靠近不算拉到",
        L"[策略] 10 砍树：标记的关键树长回来就砍，从英雄这一侧砍；开双野前先砍通道树",
        L"[策略] 11 换区：当前区清空立刻去下一个有野的区，不原地停留；空档去囤 I5",
        L"[策略] 12 卡视野：打 I5 时退到树后 (976, -4464) hold，逼远程怪绕树近身",
    };
    for (const wchar_t *line : kAxeStrategies) aiMarkSay(kAiMsgOk, L"%ls", line);
    for (int i = 0; i < kAiAxeAreaCount; ++i) {
        float sx = kAiAxeAreas[i].standX, sy = kAiAxeAreas[i].standY;
        aiAxeSafeStand(&sx, &sy);
        if (sx != kAiAxeAreas[i].standX || sy != kAiAxeAreas[i].standY)
            aiAxeLog(L"[技巧]", L"站位 (%.0f, %.0f) 在封野盒里，挪到 (%.0f, %.0f)，不封野", kAiAxeAreas[i].standX, kAiAxeAreas[i].standY, sx, sy);
    }
}

static void aiAxeRecordRankNow(float clockSec, int heroLevel, bool delivered)
{
    AiAxeState &a = g_aiAxe;
    if (a.rankRecorded) return;
    a.rankRecorded = true;

    AiRankEntry e;
    e.category = L"axe_blink";
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t ts[32];
    swprintf_s(ts, L"%02u-%02u %02u:%02u", st.wMonth, st.wDay, st.wHour, st.wMinute);
    e.timestamp = ts;
    e.version = L"v50";
    e.buySec = (a.blinkBuyClock > 0.0f) ? a.blinkBuyClock : (delivered ? clockSec : 9999.0f);
    e.deliverSec = delivered ? clockSec : 9999.0f;

    // 估算总经济增量（出门 625 金 + 已购后续装 + 大药 + 现有金币 - 625）÷ 游戏分钟数
    int spentLater = a.salvesBought * 110;
    for (int i = 0; i < a.laterIdx && i < kAiAxeLaterCount; ++i) spentLater += (int)kAiAxeLater[i].gold;
    const float refSec = (e.buySec < 8999.0f) ? e.buySec : clockSec;
    const float mins = (refSec > 60.0f) ? (refSec / 60.0f) : 1.0f;
    const int netEarned = spentLater + (int)aiLocalGold() - 30;   // 出门装后剩 30 金
    e.gpm = (netEarned > 0) ? (int)lroundf((float)netEarned / mins) : 0;
    e.level = heroLevel;
    e.camps = a.campsCleared;
    e.heroDeaths = a.heroDeaths;
    e.courierDeaths = a.courierDeaths;
    e.idleSec = (int)(a.idleMs / 1000ULL);
    e.doublePulls = a.doublePullCount;
    e.triplePulls = a.triplePullCount;

    static const wchar_t *const kShortRune[8] = { L"?", L"双", L"极", L"幻", L"隐", L"恢", L"金", L"?" };
    std::wstring rstr;
    for (int r = 1; r <= 6; ++r) {
        if (a.runeCounts[r] > 0) {
            wchar_t rb[16];
            swprintf_s(rb, L"%ls×%d", kShortRune[r], a.runeCounts[r]);
            if (!rstr.empty()) rstr += L" ";
            rstr += rb;
        }
    }
    e.runes = rstr.empty() ? L"无" : rstr;

    aiHudRecordRank(e);
    aiAxeLog(L"[任务]", L"🏆 [排行已记录] 斧王打野出跳：买 %.1fs / 到 %.1fs | GPM %d | Lv%d 清%d野 | 死%d(鸡%d) 空闲%ds 双野%d 三野%d | 符:%ls",
             e.buySec, e.deliverSec, e.gpm, e.level, e.camps,
             e.heroDeaths, e.courierDeaths, e.idleSec, e.doublePulls, e.triplePulls, e.runes.c_str());
}

static void aiAxeStop(const wchar_t *why)
{
    if (!g_aiAxe.active) return;
    const float clk = aiGameClock(GetTickCount64());
    if (clk >= 300.0f && !g_aiAxe.rankRecorded) aiAxeRecordRankNow(clk, 0, false);
    g_aiAxe.active = false;
    aiAxeLog(L"[任务]", L"斧王打野停止：%ls（清了 %d 个野点）", why, g_aiAxe.campsCleared);
}

static void aiAxeStatus(ULONGLONG now)
{
    const AiAxeState &a = g_aiAxe;
    const float clock = aiGameClock(now);
    aiMarkSay(kAiMsgInfo, L"[任务] 斧王打野 %ls | 阶段 %d | %ls | 清野 %d | 后续装备 %d/%d | 小鸡阶段 %d | 鞋 %ls | 游戏钟 %d:%02d",
              a.active ? L"进行中" : L"未开始", a.phase, kAiAxeAreas[a.area].name, a.campsCleared, a.laterIdx, kAiAxeLaterCount,
              a.courierStage, a.tranqType ? (a.tranqOnGround ? L"在地上" : L"在身上") : L"还没有",
              clock < 0 ? 0 : (int)clock / 60, clock < 0 ? 0 : (int)clock % 60);
}

static bool aiAxeBuyOne(const AiAxeBuy &b, const AiInventory &inv, bool remote = false)
{
    if (!remote) {
        int empty = 0;
        for (int i = 0; i < 6; ++i) if (inv.types[i] == 0) ++empty;
        if (empty == 0) return false;
    }
    if (aiLocalGold() < b.gold) return false;
    if (!requestItemBuyByIndex(b.index, 0)) return false;
    aiAxeLog(L"[任务]", L"%ls买 %ls（%u 金，现有 %u）", remote ? L"远程" : L"在泉水", b.name, b.gold, aiLocalGold());
    return true;
}

static void aiAxeMove(float x, float y)
{
    if (aiSelectHero()) aiOrderTarget(0x000D0012u, x, y, 0xFFFFFFFFu, 0xFFFFFFFFu);
}

static bool aiAxeAttack(uint32_t handle, float x, float y)
{
    uint32_t t1 = 0, t2 = 0;
    if (!aiResolveUnitObjectIds(handle, &t1, &t2, nullptr) || !aiSelectHero()) return false;
    return aiOrderTarget(0x000D000Fu, x, y, t1, t2);
}

// 给非英雄单位（如幻象）下令：取消选英雄 → 选该单位 → 下令 → 取消选该单位 → 切回英雄
static bool aiAxeOrderUnit(uint32_t unit, uint32_t orderId, float x, float y, uint32_t t1, uint32_t t2)
{
    const uint32_t hero = aiLocalHeroHandle();
    uint32_t h1 = 0, h2 = 0, ht = 0, u1 = 0, u2 = 0, ut = 0;
    if (!hero || !unit || !aiResolveUnitObjectIds(hero, &h1, &h2, &ht) || !aiResolveUnitObjectIds(unit, &u1, &u2, &ut))
        return false;
    unsigned char buf[64] = {};
    uint32_t len = buildSelectionSwitchAction(buf, h1, h2, u1, u2, ut);
    if (!aiEnqueue(buf, len)) return false;
    const bool ok = aiOrderTarget(orderId, x, y, t1, t2);
    len = buildSelectionSwitchAction(buf, u1, u2, h1, h2, ht);
    aiEnqueue(buf, len);
    g_aiHeroSelectedTick = GetTickCount64();
    return ok;
}

// 给非英雄单位下无目标指令（如小鸡用物品栏 useslot 0xD0028+格）：选该单位 → 下令 → 切回英雄
static bool aiAxeOrderUnitImmediate(uint32_t unit, uint32_t orderId)
{
    const uint32_t hero = aiLocalHeroHandle();
    uint32_t h1 = 0, h2 = 0, ht = 0, u1 = 0, u2 = 0, ut = 0;
    if (!hero || !unit || !aiResolveUnitObjectIds(hero, &h1, &h2, &ht) || !aiResolveUnitObjectIds(unit, &u1, &u2, &ut))
        return false;
    unsigned char buf[64] = {};
    uint32_t len = buildSelectionSwitchAction(buf, h1, h2, u1, u2, ut);
    if (!aiEnqueue(buf, len)) return false;
    const bool ok = aiOrderImmediate(orderId);
    len = buildSelectionSwitchAction(buf, u1, u2, h1, h2, ht);
    aiEnqueue(buf, len);
    g_aiHeroSelectedTick = GetTickCount64();
    return ok;
}

// 任意单位物品栏第 slot 格物品的网络对象 ID（物品指令要带）
static bool aiAxeUnitItemIds(uint32_t unit, int slot, uint32_t *i1, uint32_t *i2)
{
    uint32_t item = 0;
    if (!unit || slot < 0 || slot > 5 || !g_aiNativeImpl[AI_NATIVE_UNIT_ITEM_IN_SLOT]) return false;
    if (!aiCallNative2(g_aiNativeImpl[AI_NATIVE_UNIT_ITEM_IN_SLOT], unit, (uint32_t)slot, &item) || item == 0) return false;
    void *agent = aiFindAgentInRing(item, 0);
    if (!agent || !isReadable(agent, 0x40)) return false;
    *i1 = *(uint32_t *)((char *)agent + 0x0C);
    *i2 = *(uint32_t *)((char *)agent + 0x10);
    return *i1 != 0xFFFFFFFFu && *i2 != 0xFFFFFFFFu;
}

// 让小鸡使用物品栏第 slot 格（无目标，如切换圣殿指环）。物品使用指令必须带物品自己的网络对象 ID（同 aiUseItemNow），
// 只发 0x10 + useslot 不带物品 ID 游戏不认（2026-11-28 实测：指环 I067 → I067 没切换）
static bool aiAxeCourierUseItem(uint32_t courier, int slot)
{
    const uint32_t hero = aiLocalHeroHandle();
    uint32_t h1 = 0, h2 = 0, ht = 0, u1 = 0, u2 = 0, ut = 0, item = 0;
    if (!hero || !courier || slot < 0 || slot > 5 || !g_aiNativeImpl[AI_NATIVE_UNIT_ITEM_IN_SLOT]) return false;
    if (!aiCallNative2(g_aiNativeImpl[AI_NATIVE_UNIT_ITEM_IN_SLOT], courier, (uint32_t)slot, &item) || item == 0) return false;
    void *agent = aiFindAgentInRing(item, 0);
    if (!agent || !isReadable(agent, 0x40)) return false;
    const uint32_t i1 = *(uint32_t *)((char *)agent + 0x0C), i2 = *(uint32_t *)((char *)agent + 0x10);
    if (i1 == 0xFFFFFFFFu || i2 == 0xFFFFFFFFu) return false;
    if (!aiResolveUnitObjectIds(hero, &h1, &h2, &ht) || !aiResolveUnitObjectIds(courier, &u1, &u2, &ut)) return false;
    unsigned char buf[64] = {};
    uint32_t len = buildSelectionSwitchAction(buf, h1, h2, u1, u2, ut);
    if (!aiEnqueue(buf, len)) return false;
    const bool ok = aiSendItemOrder(0, 0x000D0028u + (uint32_t)slot, i1, i2, 0.0f, 0.0f, 0, 0);
    len = buildSelectionSwitchAction(buf, u1, u2, h1, h2, ht);
    aiEnqueue(buf, len);
    g_aiHeroSelectedTick = GetTickCount64();
    return ok;
}

// 圣殿指环（王者之戒）背包形态 I067 / I06A（切换时同格互换）
static int aiAxeBasiliusSlot(const AiInventory &inv)
{
    if (!inv.valid) return -1;
    for (int i = 0; i < 6; ++i) if (inv.types[i] == AI_FC("I067") || inv.types[i] == AI_FC("I06A")) return i;
    return -1;
}

// 6.83d 静谧之鞋共 6 个物品 ID（ItemStrings）：I0OF / I0OG / I0OH 完好、I0OI 破损、I0OJ / I0OK 禁用。
// 2026-11-27 实测：5:06 丢鞋后背包、地上都按 I0OG/I0OI 找不到 → 地图换了形态，原代码 18s 后把鞋丢在野区。
static bool aiAxeIsTranqId(uint32_t t)
{
    return t == AI_FC("I0OF") || t == AI_FC("I0OG") || t == AI_FC("I0OH")
        || t == AI_FC("I0OI") || t == AI_FC("I0OJ") || t == AI_FC("I0OK");
}
static bool aiAxeIsTranq(uint32_t t, uint32_t learned)
{
    return t && (aiAxeIsTranqId(t) || t == learned);
}

static int aiAxeFindTranqSlot(const AiInventory &inv, uint32_t learned)
{
    for (int i = 0; i < 6; ++i) if (aiAxeIsTranq(inv.types[i], learned)) return i;
    return -1;
}

// 实时枚举地上静谧之鞋
struct AiAxeTranqScanCtx : AiItemScanCtx { bool anyItem = false; bool logAll = false; int logged = 0; };
static int __fastcall aiAxeTranqEnumCb(void *widget, void *userData)
{
    AiAxeTranqScanCtx *c = reinterpret_cast<AiAxeTranqScanCtx *>(userData);
    if (!widget || !c || !isReadable(widget, 0x40)) return 1;
    void **vt = *reinterpret_cast<void ***>(widget);
    if (!vt || !isReadable(vt, 0x140)) return 1;
    if (reinterpret_cast<AiDestructGetClassIdFn>(vt[0x1C / 4])(widget) != 0x6974656Du) return 1;
    const char *p = reinterpret_cast<const char *>(widget);
    const uint32_t type = *reinterpret_cast<const uint32_t *>(p + 0x30);
    // anyItem：兜底模式，丢鞋点附近任何非神符物品都算（防地图再换成别的 ID）
    if (c->anyItem ? aiIsRuneType(type) : !aiAxeIsTranqId(type)) return 1;
    if (c->logAll && c->logged < 8) {
        ++c->logged;
        void *lp = reinterpret_cast<AiDestructGetPosObjFn>(vt[0xB8 / 4])(widget);
        float lxyz[3] = { 0, 0, 0 };
        if (lp && isReadable(lp, 0x10)) c->getWorldPos(lp, lxyz);
        const float ld = aiDist(lxyz[0], lxyz[1], c->cx, c->cy);
        if (ld <= 900.0f) {
            char fc[5] = { (char)(type >> 24), (char)(type >> 16), (char)(type >> 8), (char)type, 0 };
            aiAxeLog(L"[技巧]", L"丢鞋点附近地上物品 %hs (%.0f, %.0f) 距 %.0f 死=%d", fc, lxyz[0], lxyz[1], ld,
                     reinterpret_cast<AiDestructIsDeadFn>(vt[0x13C / 4])(widget));
        }
    }
    if (reinterpret_cast<AiDestructIsDeadFn>(vt[0x13C / 4])(widget) != 0) return 1;
    void *pos = reinterpret_cast<AiDestructGetPosObjFn>(vt[0xB8 / 4])(widget);
    if (!pos || !isReadable(pos, 0x10)) return 1;
    float xyz[3] = { 0, 0, 0 };
    c->getWorldPos(pos, xyz);
    const float dx = xyz[0] - c->cx, dy = xyz[1] - c->cy;
    const float d2 = dx * dx + dy * dy;
    if (!(d2 <= c->r2) || (c->have && d2 >= c->bestD2)) return 1;
    if (*reinterpret_cast<const uint32_t *>(p + 0x0C) == 0xFFFFFFFFu) return 1;
    c->bestD2 = d2;
    c->found.type = type;
    c->found.obj1 = *reinterpret_cast<const uint32_t *>(p + 0x0C);
    c->found.obj2 = *reinterpret_cast<const uint32_t *>(p + 0x10);
    c->found.x = xyz[0];
    c->found.y = xyz[1];
    c->have = true;
    return 1;
}

static bool aiAxeFindGroundTranq(float x, float y, float radius, AiGroundItem *out, bool anyItem = false, bool logAll = false)
{
    if (!g_gameDllBaseAddress || !g_offsetForGameEnumWidgetsInRect || !g_offsetForGameGetWidgetWorldPos) return false;
    const float rect[4] = { -16384.0f, -16384.0f, 16384.0f, 16384.0f };
    AiAxeTranqScanCtx c;
    c.anyItem = anyItem; c.logAll = logAll;
    c.getWorldPos = reinterpret_cast<GameGetWidgetWorldPosFn>(g_gameDllBaseAddress + g_offsetForGameGetWidgetWorldPos);
    c.cx = x; c.cy = y; c.r2 = radius * radius;
    void *fn = reinterpret_cast<void *>(g_gameDllBaseAddress + g_offsetForGameEnumWidgetsInRect);
#if defined(_MSC_VER)
    ++g_softSehDepth;
    __try {
        reinterpret_cast<GameEnumWidgetsInRectFn>(fn)(rect, 0x04F70000u, 0u, 0u, &aiAxeTranqEnumCb, &c);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        --g_softSehDepth;
        return false;
    }
    --g_softSehDepth;
#else
    reinterpret_cast<GameEnumWidgetsInRectFn>(fn)(rect, 0x04F70000u, 0u, 0u, &aiAxeTranqEnumCb, &c);
#endif
    if (!c.have) return false;
    *out = c.found;
    return true;
}

// 静谧之鞋：打架前放脚下 40 码（只丢完好形态 I0OG，绝不丢已失效 I0OI），返回 true 表示刚下丢鞋指令需等 450ms
static bool aiAxeTranqDrop(const AiHeroCtx &c, const AiInventory &inv, float awayX, float awayY, ULONGLONG now)
{
    AiAxeState &a = g_aiAxe;
    if (a.tranqOnGround) return false;
    int slot = -1;
    for (int i = 0; i < 6; ++i) if (inv.types[i] == AI_FC("I0OG")) { slot = i; break; }
    if (slot < 0) return false;
    if (!a.tranqType) a.tranqType = inv.types[slot];
    uint32_t i1 = 0, i2 = 0;
    if (!aiItemObjectIds(slot, &i1, &i2) || !aiSelectHero()) return false;
    const float d = (std::max)(1.0f, aiDist(c.x, c.y, awayX, awayY));
    const float dx = c.x + (awayX - c.x) / d * 30.0f, dy = c.y + (awayY - c.y) / d * 30.0f;
    if (!aiOrderDropItem(dx, dy, 0xFFFFFFFFu, 0xFFFFFFFFu, i1, i2)) return false;
    a.tranqOnGround = true;
    a.tranqDropAt = now;
    a.tranqPickStartAt = 0;
    a.tranqNearSince = 0;
    a.tranqX = dx; a.tranqY = dy; a.tranqObj1 = i1; a.tranqObj2 = i2;
    aiAxeLog(L"[技巧]", L"静谧之鞋放脚边 (%.0f, %.0f)：贴脸开打，打完立刻捡回", dx, dy);
    return true;
}

static bool aiAxeTranqPickup(const AiHeroCtx &c, const AiInventory &inv, ULONGLONG now)
{
    AiAxeState &a = g_aiAxe;
    if (!a.tranqOnGround) return false;
    const int bagSlot = aiAxeFindTranqSlot(inv, a.tranqType);
    if (bagSlot >= 0) {
        a.tranqOnGround = false;
        a.tranqPickStartAt = 0;
        a.tranqNearSince = 0;
        a.tranqMissLogged = false;
        a.groundTranqType = 0;
        aiAxeLog(L"[技巧]", L"静谧之鞋已捡回（栏位 %d）", bagSlot + 1);
        return false;
    }
    if (a.tranqPickStartAt == 0) a.tranqPickStartAt = now;

    // 若地上枚举碰巧扫到最新对象 ID 则顺便更新，但不因扫不到而误放弃（1.26 下枚举可能不命中）
    AiGroundItem liveItem;
    bool seen = aiAxeFindGroundTranq(a.tranqX, a.tranqY, 650.0f, &liveItem);
    if (!seen) seen = aiAxeFindGroundTranq(a.tranqX, a.tranqY, 300.0f, &liveItem, true);   // 兜底：丢鞋点 300 内任何物品
    if (seen) {
        if (liveItem.type != a.groundTranqType) {
            char fc[5] = { (char)(liveItem.type >> 24), (char)(liveItem.type >> 16), (char)(liveItem.type >> 8), (char)liveItem.type, 0 };
            aiAxeLog(L"[技巧]", L"地上找到静谧之鞋 %hs (%.0f, %.0f)，走过去捡", fc, liveItem.x, liveItem.y);
            a.groundTranqType = liveItem.type;
        }
        a.tranqX = liveItem.x;
        a.tranqY = liveItem.y;
        a.tranqObj1 = liveItem.obj1;
        a.tranqObj2 = liveItem.obj2;
        a.tranqLastSeen = now;
    } else if (!a.tranqMissLogged && now - a.tranqPickStartAt > 3000) {
        a.tranqMissLogged = true;   // 诊断：把丢鞋点 900 内地上的物品都打出来（核 1.26 地上物品枚举）
        AiGroundItem dummy;
        aiAxeFindGroundTranq(a.tranqX, a.tranqY, 1.0f, &dummy, true, true);
        aiAxeLog(L"[技巧]", L"3s 仍没在地上找到静谧之鞋（丢鞋点 %.0f, %.0f），上面是附近地上物品", a.tranqX, a.tranqY);
    }

    // 兜底：地上还看得见鞋就一直捡；连续 18s 看不见才放弃（鞋被拿走 / 被换掉）
    const ULONGLONG lastSeen = a.tranqLastSeen > a.tranqPickStartAt ? a.tranqLastSeen : a.tranqPickStartAt;
    if (now - lastSeen > 18000) {
        a.tranqOnGround = false;
        a.tranqPickStartAt = 0;
        a.tranqNearSince = 0;
        aiAxeLog(L"[技巧]", L"捡静谧之鞋超时（18s），解除等待继续打野");
        return false;
    }

    if (now >= a.nextPick && aiSelectHero()) {
        a.nextPick = now + 800;
        aiOrderTarget(0x000D0003u, a.tranqX, a.tranqY, a.tranqObj1, a.tranqObj2);   // smart = 走过去右键捡起
    }
    return true;
}

// 远程买装 + 小鸡运货：静谧之鞋三件 + 跳刀（以及 5 级前提前买 1 瓶大药防止回家）
// 小鸡取货点：真泉水单位 nfoh 的位置（2026-11-27 实测近卫 nfoh 在 (-7296, -7200)，比 aiAxeFountain 的 (-6900, -6750)
// 远 600；h0BV「收集你的物品」只在泉水范围内有效，小鸡停在 1300 外连按 5 次都没取到）。每局找一次，找不到用旧坐标。
static bool aiAxeCourierHome(float *x, float *y)
{
    static uint32_t s_fountain = 0;
    static float s_x = 0.0f, s_y = 0.0f;
    float fx = 0.0f, fy = 0.0f;
    aiAxeFountain(1, &fx, &fy);
    if (s_fountain) {
        float life = 0.0f;
        if (aiQueryLife(s_fountain, &life) && life > 0.405f) { *x = s_x; *y = s_y; return true; }
        s_fountain = 0;   // 换局了：句柄失效，重找
    }
    uint32_t cand[8] = {};
    int n = 0;
    {
        std::lock_guard<std::mutex> lock(g_aiUnitMutex);
        for (const auto &kv : g_aiUnits)
            if (kv.second.typeId == AI_FC("nfoh") && n < 8) cand[n++] = kv.second.handle;
    }
    float best = 1e30f;
    for (int i = 0; i < n; ++i) {
        float ux = 0.0f, uy = 0.0f;
        if (!aiQueryPosition(cand[i], &ux, &uy)) continue;
        const float d = aiDist(ux, uy, fx, fy);
        if (d < best && d < 2500.0f) { best = d; s_fountain = cand[i]; s_x = ux; s_y = uy; }
    }
    if (s_fountain) {
        aiAxeLog(L"[任务]", L"泉水单位 nfoh 在 (%.0f, %.0f)：小鸡回这里取货", s_x, s_y);
        *x = s_x; *y = s_y;
        return true;
    }
    *x = fx; *y = fy;
    return false;
}

// 野点睡眠状态（War3Analysis/analyses/war3-neutral-creep-sleep.md，2026-11-27 用户：睡着的野点英雄打，醒着的小鸡拉）：
// 只看本地玩家看得见的野怪（memory ai-no-invisible-info）。1 = 至少一只在睡；0 = 看得见的全醒着；-1 = 看不见 / 读不到
static int aiAxeCampSleepState(float cx, float cy)
{
    std::vector<uint32_t> cand;
    {
        std::lock_guard<std::mutex> lock(g_aiUnitMutex);
        for (const auto &kv : g_aiUnits) if (kv.second.ownerId == 12 && kv.second.isHero != 1) cand.push_back(kv.second.handle);
    }
    int seen = 0, asleep = 0;
    for (uint32_t h : cand) {
        float hp = 0.0f, ux = 0.0f, uy = 0.0f;
        if (!aiQueryLife(h, &hp) || hp <= 0.405f || !aiQueryPosition(h, &ux, &uy) || aiDist(ux, uy, cx, cy) > 550.0f) continue;
        bool vis = false;
        if (!aiCheckUnitVisibleToLocal(h, &vis) || !vis) continue;
        bool sl = false;
        if (!aiQueryUnitSleeping(h, &sl)) return -1;
        ++seen;
        if (sl) ++asleep;
    }
    if (seen == 0) return -1;
    return asleep > 0 ? 1 : 0;
}

// 野点附近看得见的野怪：home = 离出生点 <= 250（还在原地），chase = 250~1200（被拉出来追）
static void aiAxeCountCampCreeps(float cx, float cy, int *home, int *chase)
{
    *home = 0; *chase = 0;
    std::vector<uint32_t> cand;
    {
        std::lock_guard<std::mutex> lock(g_aiUnitMutex);
        for (const auto &kv : g_aiUnits) if (kv.second.ownerId == 12 && kv.second.isHero != 1) cand.push_back(kv.second.handle);
    }
    for (uint32_t h : cand) {
        float hp = 0.0f, ux = 0.0f, uy = 0.0f;
        bool vis = false;
        if (!aiQueryLife(h, &hp) || hp <= 0.405f || !aiQueryPosition(h, &ux, &uy)) continue;
        if (!aiCheckUnitVisibleToLocal(h, &vis) || !vis) continue;
        const float d = aiDist(ux, uy, cx, cy);
        if (d <= 250.0f) ++*home;
        else if (d <= 1200.0f) ++*chase;
    }
}

static void aiAxeTickCourier(const AiHeroCtx &c, const AiInventory &inv, bool hasTranq, ULONGLONG now)
{
    AiAxeState &a = g_aiAxe;
    if (a.phase == 0 || a.phase == 3) return;

    float clife = 0.0f;
    // 小鸡掉血 / 死亡日志：写清楚当时在干什么（送货 courierStage / 囤野 courierStackStep / 借鞋）
    if (a.courier) {
        float lh = 0.0f, lx = 0.0f, ly = 0.0f;
        const bool alive = aiQueryLife(a.courier, &lh) && lh > 0.405f;
        auto doing = [&]() -> const wchar_t * {
            if (a.courierStage == 3 || a.courierStage == 4) return L"送货途中（去英雄身边）";
            if (a.courierStage == 1 || a.courierStage == 2) return L"回泉水取货";
            if (a.courierStackStep == 2) return L"囤野：走向野点";
            if (a.courierStackStep == 3) return L"囤野：切换后逃离";
            if (a.courierStackStep == 1) return L"囤野：林子里等";
            if (a.courierHealing) return L"借鞋回血";
            return L"空闲";
        };
        if (!alive && a.courierLastHp > 0.0f) {
            ++a.courierDeaths;
            aiAxeLog(L"[小鸡]", L"💀 小鸡死了：最后位置 (%.0f, %.0f) 最后血量 %.0f，当时在「%ls」", a.courierLastX, a.courierLastY, a.courierLastHp, doing());
            aiMarkSay(kAiMsgErr, L"[小鸡] 💀 小鸡死了（%ls，位置 %.0f, %.0f）", doing(), a.courierLastX, a.courierLastY);
            a.courierLastHp = 0.0f;
        } else if (alive) {
            if (aiQueryPosition(a.courier, &lx, &ly)) { a.courierLastX = lx; a.courierLastY = ly; }
            if (a.courierLastHp > 0.0f && lh < a.courierLastHp - 4.0f && now - a.courierHurtLogAt > 1500) {
                a.courierHurtLogAt = now;
                aiAxeLog(L"[小鸡]", L"小鸡掉血 %.0f → %.0f，位置 (%.0f, %.0f)，在「%ls」", a.courierLastHp, lh, lx, ly, doing());
                if (lh < 45.0f) aiMarkSay(kAiMsgInfo, L"[小鸡] 残血 %.0f（%ls）", lh, doing());
            }
            // 从残血（< 45）回到满血（>= 74）：绿字
            if (a.courierLastHp > 0.0f && a.courierLastHp < 45.0f && lh >= 74.0f) a.courierWasLow = true;
            if (lh < 45.0f) a.courierWasLow = true;
            if (a.courierWasLow && lh >= 74.0f) {
                a.courierWasLow = false;
                aiMarkSay(kAiMsgOk, L"[小鸡] 血量回满 %.0f", lh);
            }
            a.courierLastHp = lh;
        }
    }
    if (!a.courier || !aiQueryLife(a.courier, &clife) || clife <= 0.405f) {
        a.courier = aiLaneFindCourier(c.hero);
        if (!a.courier) return;
    }

    // 核对上一笔远程购买是否扣款成功
    if (a.buyPending) {
        if (now - a.buyPendingAt < 1000) return;
        const uint32_t curGold = aiLocalGold();
        // 只要金币比买前少就算扣了款（2026-11-27：原「before >= cur + cost - 25」在这 1s 里杀怪进账 > 25 就误判没扣，
        // 12:26:55 / 12:28:07 连买两个恢复指环白花 350）。没扣款时金币只会 >= 买前。
        const bool paid = (curGold < a.buyGoldBefore);
        a.buyPending = false;
        if (paid && a.buyPendingBasilius) {
            // 圣殿指环两件都扣款进储藏处后才叫小鸡去取（两件在小鸡身上合成；只取一件会被当成普通货送给英雄）
            a.buyPendingBasilius = false;
            ++a.basiliusStep;
            aiAxeLog(L"[任务]", L"小鸡的圣殿指环：第 %d/2 件已扣款进储藏处", a.basiliusStep);
            if (a.basiliusStep >= 2) {
                a.stashHasItems = true;
                if (a.courierStage == 0) { a.courierStage = 1; a.courierNext = now + 400; a.courierTries = 0; }
            }
            return;
        }
        a.buyPendingBasilius = false;
        if (paid) {
            a.stashHasItems = true;
            if (a.buyPendingSalve) {
                ++a.salvesBought;
                a.salveInStash = true;
                aiAxeLog(L"[任务]", L"远程大药已扣款进储藏处（第 %d 瓶）", a.salvesBought);
            } else {
                if (a.laterIdx == 2) {
                    for (int i = 0; i < 6; ++i) a.preTypes[i] = inv.types[i];
                    a.watchTranq = true;
                    a.watchUntil = now + 45000;
                } else if (a.laterIdx == 3 && a.blinkBuyClock < 0.0f) {
                    a.blinkBuyClock = aiGameClock(now);
                }
                ++a.laterIdx;
            }
            if (a.courierStage == 0) {
                if (a.salveInStash || a.laterIdx >= 2) {
                    a.courierStage = 1;
                    a.courierNext = now + 400;
                    a.courierTries = 0;
                }
            }
        }
        return;
    }

    // 远程购买检查
    if (now >= a.nextBuy) {
        int salves = 0;
        for (int i = 0; i < 6; ++i) if (inv.tags[i] == AI_ITEM_SALVE) salves += inv.charges[i] > 0 ? inv.charges[i] : 1;
        // 5 级前没鞋：第 1 瓶血 < 92% 立刻优先买（0:40 下单 1:10 送达，杜绝 1:24 残血干等 15s）；第 2 瓶仅在极危（血 < 22%）时应急买，确保 3:50 静谧之鞋！
        const float salveNeedHp = (a.salvesBought == 0) ? 0.92f : 0.22f;
        if (!hasTranq && c.level < 5 && salves == 0 && a.salvesBought < 2 && a.courierStage == 0 && a.laterIdx < 3
            && (a.salvesBought == 0 || now - a.salveUsedAt >= 30000) && c.lifeRatio < salveNeedHp && aiLocalGold() >= 110) {
            a.buyGoldBefore = aiLocalGold();
            if (aiAxeBuyOne(kAiAxeOpening[3], inv, true)) {
                a.buyPending = true;
                a.buyPendingSalve = true;
                a.buyExpectedCost = kAiAxeOpening[3].gold;
                a.buyPendingAt = now;
                a.nextBuy = now + 1500;
                return;
            }
        }
        // 圣殿指环给小鸡囤野（2026-11-27 用户：先给小鸡出一个圣殿指环）：静谧之鞋到手后、7:30 前、储藏处空、小鸡空闲时，
        // 远程买 艺人面罩(#31, 325) + 守护指环(#20, 200)，小鸡一起取 → 身上合成王者之戒 I067
        {
            const float bclock = aiGameClock(now);
            // 2026-11-28 用户：「Buy ring earlier」—— 鞋子后才买，小鸡 ~7:00 才拿到指环，10:00 前只囤了 1 次 → 改成出门装后第一件就买
            // 2026-11-28 用户：「Drop the ring」—— 带指环的局 10:00 只有 920~1466 金（不含指环 525），不带指环最好 2023 → 不再买。
            // 小鸡切换指环囤野的代码保留（没有指环就不会走到）
            constexpr bool kBuyBasilius = false;
            if (kBuyBasilius && a.basiliusStep < 2 && a.courierStage == 0 && !a.stashHasItems && bclock > 0.0f && bclock < 450.0f) {
                static const AiAxeBuy kBasParts[2] = { { 31, 325, nullptr, L"艺人面罩（圣殿指环）" }, { 20, 200, nullptr, L"守护指环（圣殿指环）" } };
                const AiAxeBuy &bb = kBasParts[a.basiliusStep];
                const uint32_t needGold = (a.basiliusStep == 0) ? 525u : 200u;
                if (aiLocalGold() >= needGold) {
                    a.buyGoldBefore = aiLocalGold();
                    if (aiAxeBuyOne(bb, inv, true)) {
                        a.buyPending = true;
                        a.buyPendingSalve = false;
                        a.buyPendingBasilius = true;
                        a.buyExpectedCost = bb.gold;
                        a.buyPendingAt = now;
                        a.nextBuy = now + 1500;
                        return;
                    }
                }
            }
        }
        // 按顺序买静谧之鞋三件 → 跳刀
        if (a.laterIdx < kAiAxeLaterCount) {
            const AiAxeBuy &b = kAiAxeLater[a.laterIdx];
            if (aiLocalGold() >= b.gold) {
                a.buyGoldBefore = aiLocalGold();
                if (aiAxeBuyOne(b, inv, true)) {
                    a.buyPending = true;
                    a.buyPendingSalve = false;
                    a.buyExpectedCost = b.gold;
                    a.buyPendingAt = now;
                    a.nextBuy = now + 1500;
                    return;
                }
            }
        }
    }

    // 小鸡运货状态机（v41：仅当储藏处真有大药 salveInStash 或 laterIdx>=2 才派送，守护指环与恢复指环合并一趟送，绿鞋提速 30~40s！）
    if (a.courierStage == 0) {
        if (a.stashHasItems && (a.laterIdx >= 2 || a.salveInStash)) {
            a.courierStackStep = 0;
            a.courierStage = 1;
            a.courierNext = now + 500;
            a.courierTries = 0;
            return;
        }
        // ---- v23：拿到静谧之鞋后（4:35~8:30）小鸡无运货任务时自动寻「100% 纯近战野点」连囤 3 波；
        // 出鞋前专心在泉水待命秒送大药/配件，保证 4:35 极速静谧之鞋且小鸡零阵亡！----
        float cx = 0.0f, cy = 0.0f, fx = 0.0f, fy = 0.0f;
        const bool realFountain = aiAxeCourierHome(&fx, &fy);
        if (!aiQueryPosition(a.courier, &cx, &cy)) return;
        const float clock = aiGameClock(now);
        const int minute = clock < 0.0f ? -1 : (int)(clock / 60.0f);
        const float sec = clock < 0.0f ? 0.0f : clock - (float)minute * 60.0f;
        const bool nearFountain = aiDist(cx, cy, fx, fy) < (realFountain ? 550.0f : 1400.0f);

        struct CourierCamp { const wchar_t *name; int areaIdx; float campX, campY, waitX, waitY, pullX, pullY; };
        static const CourierCamp kCC[2] = {
            // F5：等 / 撤都在东边林子 (464, -3664)（离出生点 884，离盒 272，敌方视野不易发现；Gemini 林中藏身点）
            { L"F5", 1,  -416.0f, -3584.0f,   464.0f, -3664.0f,   464.0f, -3664.0f },
            // I5：等 / 撤在西南林子 (912, -4752)（离出生点 1020，Gemini 林中藏身点）
            { L"I5", 2,  1584.0f, -3984.0f,   912.0f, -4752.0f,   912.0f, -4752.0f },
        };
        if (a.courierCampIdx >= 2) a.courierCampIdx = 0;

        // v28：地面小鸡仅 75 血，野区拉野容错太低（阵亡即丢 1.5 分钟），空闲小鸡统一在泉水待命，确保静谧之鞋与跳刀 15 秒必达！
        // 2026-11-27 用户：「你可以使用小鸡拉野吗？」→ 重新打开，但只在有静谧之鞋后、金币 < 1700（还没到快出跳刀，
        // 不用等小鸡秒送）且小鸡满血时去囤近战野点；其余时间在泉水待命
        // 只有小鸡带着圣殿指环才去囤（2026-11-27 用户：小鸡每一次拉野都会死亡，距离太短）：切换指环的 A269 是 400 码敌方 AoE，
        // 野怪索敌只有 300 码，小鸡在 ~385 码外切一下就跑（Gemini dota-683d-courier-basilius-stack.md）
        if (a.courierHealing) return;   // 小鸡在找英雄接鞋 / 带鞋回血 / 还鞋：不囤野、不回泉水
        const AiInventory cinvStack = aiReadInventory(a.courier);
        const int ringSlot = aiAxeBasiliusSlot(cinvStack);
        const bool courierMayStack = aiLocalGold() < 1700 && ringSlot >= 0
            && (clife >= 72.0f || a.courierStackStep != 0);
        if (!courierMayStack) {
            if (a.courierStackStep != 0) a.courierStackStep = 0;
            if (!nearFountain && now >= a.courierStackNext) {
                a.courierStackNext = now + 4000;
                aiAxeOrderUnit(a.courier, 0x000D0012u, fx, fy, 0xFFFFFFFFu, 0xFFFFFFFFu);
            }
            return;
        }
        // 保命优先：一旦掉血 < 68 立刻撤回泉水并切下一个野点
        // 带圣殿指环在 385 码切换后挨一下很正常（2026-11-28 实测 75→65）：带指环时 < 40 才撤回泉水，不然一次擦伤就放弃整个囤野
        if (clife < (ringSlot >= 0 ? 40.0f : 68.0f)) {
            if (a.courierStackStep != 0) {
                a.courierStackStep = 0;
                a.courierStackMinute = minute;
                a.courierCampIdx = (a.courierCampIdx + 1) % 2;
                aiAxeLog(L"[技巧]", L"小鸡掉血 %.0f，立刻撤回泉水保命并改囤 %ls！", clife, kCC[a.courierCampIdx].name);
            }
            if (!nearFountain && now >= a.courierStackNext) {
                a.courierStackNext = now + 3000;
                aiAxeOrderUnit(a.courier, 0x000D0012u, fx, fy, 0xFFFFFFFFu, 0xFFFFFFFFu);
            }
            return;
        }
        // 若当前目标野点已囤满 2 次（3 波），或英雄正在这个区刷野，自动切下一个野点
        for (int tries = 0; tries < 2; ++tries) {
            const int ci = a.courierCampIdx;
            if (a.courierCampStacks[ci] >= 2 || a.area == kCC[ci].areaIdx) {
                a.courierCampIdx = (ci + 1) % 2;
                a.courierStackStep = 0;
            } else {
                break;
            }
        }
        // 带圣殿指环后 F5 / I5 都能囤（2026-11-28 用户实测：小鸡靠近一定距离切换指环迅速撤离，能吸引野怪仇恨；只有石头人不行）
        const CourierCamp &cc = kCC[a.courierCampIdx];
        if (a.courierCampStacks[a.courierCampIdx] >= 2 || a.area == cc.areaIdx) {
            if (!nearFountain && now >= a.courierStackNext) {
                a.courierStackNext = now + 4000;
                aiAxeOrderUnit(a.courier, 0x000D0012u, fx, fy, 0xFFFFFFFFu, 0xFFFFFFFFu);
            }
            return;
        }
        if (now < a.courierStackNext) return;
        // 检测野点 550 码内是否存在远程野怪（黑暗巨魔 / 萨特 / 鹰身女妖 / 豺狼人 / 幽灵等），有远程绝不进场拉！
        auto campHasRanged = [&](float tx, float ty) -> bool {
            std::vector<uint32_t> cand;
            {
                std::lock_guard<std::mutex> lock(g_aiUnitMutex);
                for (const auto &kv : g_aiUnits) {
                    const uint32_t t = kv.second.typeId;
                    // 常见 6.83d 远程野怪 FourCC 前缀：ndtw/ndtr/ndtp(黑暗巨魔), nfsh/nfsp/nftr(森林巨魔祭司/巫医), nsty/nstl/nsts(萨特), nhar/nhrr(鹰身), ngns/ngnv/ngst(豺狼/幽灵), nkol(狗头), ngh1/ngh2(鬼魂)
                    const uint32_t p3 = t & 0xFFFFFF00u;
                    if (p3 == (AI_FC("ndtw") & 0xFFFFFF00u) || p3 == (AI_FC("nfsh") & 0xFFFFFF00u)
                        || p3 == (AI_FC("nftr") & 0xFFFFFF00u) || p3 == (AI_FC("nsty") & 0xFFFFFF00u)
                        || p3 == (AI_FC("nhar") & 0xFFFFFF00u) || p3 == (AI_FC("ngns") & 0xFFFFFF00u)
                        || p3 == (AI_FC("ngh1") & 0xFFFFFF00u) || t == AI_FC("nkol") || t == AI_FC("ngst")
                        || t == AI_FC("nrzm") || t == AI_FC("nrzb") || t == AI_FC("nrzs")) {
                        cand.push_back(kv.second.handle);
                    }
                }
            }
            for (uint32_t h : cand) {
                float hp = 0.0f, ux = 0.0f, uy = 0.0f;
                bool vis = false;   // 只用看得见的（memory ai-no-invisible-info）
                if (aiQueryLife(h, &hp) && hp > 0.405f && aiQueryPosition(h, &ux, &uy)
                    && aiDist(ux, uy, tx, ty) < 550.0f && aiCheckUnitVisibleToLocal(h, &vis) && vis) return true;
            }
            return false;
        };
        // 魔免泥土傀儡 n026（光环 A269 拉不动，要走近到 290 码）
        auto campHasGolem = [&](float tx, float ty) -> bool {
            std::vector<uint32_t> g;
            {
                std::lock_guard<std::mutex> lock(g_aiUnitMutex);
                for (const auto &kv : g_aiUnits) if (kv.second.typeId == AI_FC("n026")) g.push_back(kv.second.handle);
            }
            for (uint32_t h : g) {
                float hp = 0.0f, ux = 0.0f, uy = 0.0f;
                bool vis = false;   // 只用看得见的（memory ai-no-invisible-info）
                if (aiQueryLife(h, &hp) && hp > 0.405f && aiQueryPosition(h, &ux, &uy) && aiDist(ux, uy, tx, ty) < 550.0f
                    && aiCheckUnitVisibleToLocal(h, &vis) && vis) return true;
            }
            return false;
        };
        // 已经探到有石头人的野点：小鸡不去（换另一个），留给英雄
        {
            const int gb = aiAxeBoxIndexAt(cc.campX, cc.campY);
            if (ringSlot >= 0 && gb >= 0 && g_aiGolemCamp[gb] && a.courierStackStep <= 1) {
                a.courierStackStep = 0;
                a.courierCampIdx = (a.courierCampIdx + 1) % 2;
                return;
            }
        }
        if (a.courierStackStep == 0) {
            if (sec < 48.0f && a.courierStackMinute != minute && clife >= 72.0f) {
                a.courierStackStep = 1;
                aiAxeOrderUnit(a.courier, 0x000D0012u, cc.waitX, cc.waitY, 0xFFFFFFFFu, 0xFFFFFFFFu);
                aiAxeLog(L"[技巧]", L"小鸡出发去 %ls 盒外待命囤野（当前已囤 %d/2 次）", cc.name, a.courierCampStacks[a.courierCampIdx]);
                a.courierStackNext = now + 2000;
            }
        } else if (a.courierStackStep == 1) {
            // 林中藏身点到野点要绕树（F5 实际路程 ~1526，小鸡 350 移速 ~4.4s）：:46.5 出发，:51 左右到 385 码切换（2026-11-28 实测 :48.2 出发 :53 还差 559）
            if (sec >= 46.5f && sec < 53.0f) {
                if (ringSlot < 0 && aiAxeCampSleepState(cc.campX, cc.campY) == 1) {   // 带指环时睡着的也拉得醒（A269）
                    // 睡着的野点小鸡走近也不追（只有被打才醒）→ 留给英雄去打，小鸡这分钟换下一个野点
                    a.courierStackStep = 0;
                    a.courierStackMinute = minute;
                    a.courierCampIdx = (a.courierCampIdx + 1) % 2;
                    aiAxeLog(L"[技巧]", L"%ls 野怪在睡觉，小鸡拉不动（留给英雄打），改囤 %ls", cc.name, kCC[a.courierCampIdx].name);
                    a.courierStackNext = now + 1500;
                } else if (ringSlot >= 0 && campHasGolem(cc.campX, cc.campY)) {
                    // 石头人（泥土傀儡 n026 魔免）切换圣殿指环拉不动（用户实测）→ 留给英雄清，小鸡这分钟改囤另一个野点
                    a.courierStackStep = 0;
                    a.courierStackMinute = minute;
                    a.courierCampIdx = (a.courierCampIdx + 1) % 2;
                    aiAxeLog(L"[技巧]", L"%ls 有石头人（魔免，指环拉不动），留给英雄清；小鸡改囤 %ls", cc.name, kCC[a.courierCampIdx].name);
                    a.courierStackNext = now + 1500;
                } else if (ringSlot < 0 && campHasRanged(cc.campX, cc.campY)) {
                    a.courierStackStep = 0;
                    a.courierCampIdx = (a.courierCampIdx + 1) % 2;
                    aiAxeLog(L"[技巧]", L"%ls 检测到远程野怪，小鸡安全跳过并改囤 %ls！", cc.name, kCC[a.courierCampIdx].name);
                    a.courierStackNext = now + 1500;
                } else {
                    a.courierStackStep = 2;
                    a.courierPullStartHp = clife;
                    aiAxeOrderUnit(a.courier, 0x000D0012u, cc.campX, cc.campY, 0xFFFFFFFFu, 0xFFFFFFFFu);
                    a.courierStackNext = now + 350;
                }
            } else {
                // 指环要从 I067 切到 I06A 才拉得动（2026-11-28 实测：I067→I06A 拉成功 3 次，I06A→I067 白天 4 只醒着的都没动）。
                // 现在是 I06A 就趁在 400 码外先切回 I067，到 :50 切过去那一下才拉野
                if (ringSlot >= 0 && cinvStack.types[ringSlot] == AI_FC("I06A") && aiDist(cx, cy, cc.campX, cc.campY) > 520.0f
                    && now - a.courierHealOrderAt > 1500) {
                    a.courierHealOrderAt = now;
                    aiAxeCourierUseItem(a.courier, ringSlot);
                    aiAxeLog(L"[小鸡]", L"指环是 I06A，在 400 码外先切回 I067（下次切到 I06A 才拉野）");
                }
                // 等的时候站在离出生点 650、林子那一侧（野怪索敌只有 300，安全）：看得见野点，能探出石头人，:46.5 出发到 415 码只要走 235
                {
                    float dx = cc.waitX - cc.campX, dy = cc.waitY - cc.campY;
                    const float dl = sqrtf(dx * dx + dy * dy);
                    if (dl > 1.0f) { dx /= dl; dy /= dl; } else { dx = 1.0f; dy = 0.0f; }
                    const float wx = cc.campX + dx * 650.0f, wy = cc.campY + dy * 650.0f;
                    if (aiDist(cx, cy, wx, wy) > 120.0f)
                        aiAxeOrderUnit(a.courier, 0x000D0012u, wx, wy, 0xFFFFFFFFu, 0xFFFFFFFFu);
                }
                a.courierStackNext = now + 1800;
            }
        } else if (a.courierStackStep == 2) {
            // 靠近中刚看清野怪在睡觉：拉不动，撤回换点
            if (ringSlot < 0 && aiAxeCampSleepState(cc.campX, cc.campY) == 1 && clife >= a.courierPullStartHp - 1.0f) {
                a.courierStackStep = 0;
                a.courierStackMinute = minute;
                a.courierCampIdx = (a.courierCampIdx + 1) % 2;
                aiAxeOrderUnit(a.courier, 0x000D0012u, cc.pullX, cc.pullY, 0xFFFFFFFFu, 0xFFFFFFFFu);
                aiAxeLog(L"[技巧]", L"小鸡靠近 %ls 看到野怪在睡觉，拉不动，撤出并改囤 %ls（留给英雄打）", cc.name, kCC[a.courierCampIdx].name);
                a.courierStackNext = now + 1500;
            } else
            // 靠近中若视野刚看到远程野怪，立刻撤退换点！
            if ((ringSlot < 0 && campHasRanged(cc.campX, cc.campY)) || (ringSlot >= 0 && campHasGolem(cc.campX, cc.campY))) {
                a.courierStackStep = 0;
                a.courierStackMinute = minute;
                a.courierCampIdx = (a.courierCampIdx + 1) % 2;
                aiAxeOrderUnit(a.courier, 0x000D0012u, cc.pullX, cc.pullY, 0xFFFFFFFFu, 0xFFFFFFFFu);
                aiAxeLog(L"[技巧]", L"小鸡靠近 %ls 发现%ls，立刻撤出（下分钟改囤 %ls）", cc.name,
                         ringSlot >= 0 ? L"石头人（魔免，指环拉不动，留给英雄清）" : L"远程野怪", kCC[a.courierCampIdx].name);
                a.courierStackNext = now + 1500;
            // 带指环在离出生点 400 码就切换（指环 A269 半径 400）：2026-11-28 实测 372 码切换后睡着的 F5 被叫醒，小鸡 4s 内 75→33 血
            } else if (aiDist(cx, cy, cc.campX, cc.campY) <= (ringSlot >= 0 ? 430.0f : 260.0f)
                       || clife < a.courierPullStartHp - 1.0f || sec >= 52.8f || sec < 45.0f) {
                // 带指环：在 385 码（魔免泥土傀儡 n026 拉不动光环，走到 290）切换一下圣殿指环（useslot），A269 打中野怪拉仇恨
                if (ringSlot >= 0) {
                    const float dCamp = aiDist(cx, cy, cc.campX, cc.campY);
                    // 近卫只有 F5 / E5 会刷石头人（用户 2026-11-28；石头人魔免，切换指环拉不动）。夜里小鸡视野短，415 码看不见野点的怪
                    // （实测 7:51 / 7:54：看得见 0 只，实际 n026 n026）→ 看不见就再往前走到 330（野怪索敌 300 外）再看；
                    // 看见石头人就撤（[探寻]），到 330 还是看不见就不切换（不能确认不是石头人）
                    const bool golemCampType = (wcscmp(cc.name, L"F5") == 0 || wcscmp(cc.name, L"E5") == 0);
                    int visNear = 0;
                    bool visGolem = false;
                    if (golemCampType) {
                        std::vector<std::pair<uint32_t, uint32_t>> cand;
                        {
                            std::lock_guard<std::mutex> lock(g_aiUnitMutex);
                            for (const auto &kv : g_aiUnits) if (kv.second.ownerId == 12 && kv.second.isHero != 1) cand.push_back({ kv.second.handle, kv.second.typeId });
                        }
                        for (const auto &hc : cand) {
                            float hp = 0.0f, ux = 0.0f, uy = 0.0f; bool vis = false;
                            if (!aiQueryLife(hc.first, &hp) || hp <= 0.405f || !aiQueryPosition(hc.first, &ux, &uy)) continue;
                            if (aiDist(ux, uy, cc.campX, cc.campY) > 600.0f || !aiCheckUnitVisibleToLocal(hc.first, &vis) || !vis) continue;
                            ++visNear;
                            if (hc.second == AI_FC("n026")) visGolem = true;
                        }
                    }
                    if (golemCampType && visGolem) {
                        const int gb = aiAxeBoxIndexAt(cc.campX, cc.campY);
                        if (gb >= 0 && !g_aiGolemCamp[gb]) {
                            g_aiGolemCamp[gb] = true;
                            aiMarkSay(kAiMsgInfo, L"[探寻] 小鸡看清 %ls 是石头人：不切换指环，留给英雄清", cc.name);
                        }
                        aiAxeLog(L"[探寻]", L"小鸡在 %ls 距 %.0f 看到石头人，不切换", cc.name, dCamp);
                    } else if (golemCampType && visNear == 0 && dCamp > 345.0f && sec < 53.5f) {
                        // 还看不见：再往前走一点（到 330），这一步先不切换、不撤
                        float dx = cx - cc.campX, dy = cy - cc.campY;
                        const float dl = sqrtf(dx * dx + dy * dy);
                        if (dl > 1.0f) { dx /= dl; dy /= dl; } else { dx = 1.0f; dy = 0.0f; }
                        aiAxeOrderUnit(a.courier, 0x000D0012u, cc.campX + dx * 330.0f, cc.campY + dy * 330.0f, 0xFFFFFFFFu, 0xFFFFFFFFu);
                        a.courierStackNext = now + 250;
                        return;
                    } else if (golemCampType && visNear == 0) {
                        aiAxeLog(L"[探寻]", L"小鸡走到 %ls 距 %.0f 还是看不见野怪（夜里），不确定是不是石头人，这分钟不切换", cc.name, dCamp);
                    } else if (dCamp <= 440.0f) {
                        // 记下此刻看得见的野点野怪位置（验证用）
                        a.ringSnapN = 0;
                        {
                            std::vector<uint32_t> cand;
                            {
                                std::lock_guard<std::mutex> lock(g_aiUnitMutex);
                                for (const auto &kv : g_aiUnits) if (kv.second.ownerId == 12 && kv.second.isHero != 1) cand.push_back(kv.second.handle);
                            }
                            for (uint32_t h : cand) {
                                float hp = 0.0f, ux = 0.0f, uy = 0.0f; bool vis = false;
                                if (a.ringSnapN >= 8) break;
                                if (!aiQueryLife(h, &hp) || hp <= 0.405f || !aiQueryPosition(h, &ux, &uy)) continue;
                                if (aiDist(ux, uy, cc.campX, cc.campY) > 700.0f || !aiCheckUnitVisibleToLocal(h, &vis) || !vis) continue;
                                a.ringSnapH[a.ringSnapN] = h; a.ringSnapX[a.ringSnapN] = ux; a.ringSnapY[a.ringSnapN] = uy; ++a.ringSnapN;
                            }
                        }
                        a.ringCheckAt = now + 1500;
                        a.ringTypeBefore = cinvStack.types[ringSlot];
                        // 诊断（只写日志，不参与决策）：野点 700 内实际有几只怪（含看不见的），区分「野点是空的」和「小鸡看不见」
                        {
                            int all = 0, slept = 0;
                            std::wstring types;   // 诊断：野点里都是什么怪（看 2 只的野点是不是石头人）
                            a.ringDiagHome = 0;
                            a.ringDiagCampX = cc.campX; a.ringDiagCampY = cc.campY;
                            std::vector<uint32_t> cand;
                            {
                                std::lock_guard<std::mutex> lock(g_aiUnitMutex);
                                for (const auto &kv : g_aiUnits) if (kv.second.ownerId == 12 && kv.second.isHero != 1) cand.push_back(kv.second.handle);
                            }
                            for (uint32_t h : cand) {
                                float hp = 0.0f, ux = 0.0f, uy = 0.0f; bool sl = false;
                                if (!aiQueryLife(h, &hp) || hp <= 0.405f || !aiQueryPosition(h, &ux, &uy)) continue;
                                const float dd = aiDist(ux, uy, cc.campX, cc.campY);
                                if (dd > 700.0f) continue;
                                ++all;
                                if (dd <= 250.0f) ++a.ringDiagHome;
                                {
                                    uint32_t tid = 0;
                                    if (g_aiNativeImpl[AI_NATIVE_GET_UNIT_TYPE_ID] && aiCallNative1(g_aiNativeImpl[AI_NATIVE_GET_UNIT_TYPE_ID], h, &tid)) {
                                        const std::string t = codeToString(tid);
                                        types += std::wstring(t.begin(), t.end()) + L" ";
                                    }
                                }
                                if (aiQueryUnitSleeping(h, &sl) && sl) ++slept;
                            }
                            aiAxeLog(L"[验证]", L"切换时 %ls 700 内：看得见 %d 只 / 实际 %d 只（其中睡觉 %d 只）类型：%ls", cc.name, a.ringSnapN, all, slept, types.c_str());
                        }
                        if (!aiAxeCourierUseItem(a.courier, ringSlot)) aiAxeLog(L"[验证]", L"小鸡用指环：下令失败（取不到物品对象 ID）");
                        a.ringSwitchMinute = minute;
                        aiAxeLog(L"[技巧]", L"%.1fs 小鸡在 %ls 距 %.0f 切换圣殿指环拉野，撤回林子", sec, cc.name, dCamp);
                    } else {
                        aiAxeLog(L"[技巧]", L"%.1fs 小鸡离 %ls 还有 %.0f（超出指环 400 码），这分钟不切换，撤回林子", sec, cc.name, dCamp);
                    }
                }
                a.courierStackStep = 3;
                // 逃生（2026-11-28 用户：修复信使的逃生机制）：切换后先沿「野点 → 小鸡」方向直线跑到离出生点 1300 的点（3s），
                // 不走绕树的回林子路线（实测沿路线撤 4s 内被追上 75→37），再回林子
                {
                    float dx = cx - cc.campX, dy = cy - cc.campY;
                    const float dl = sqrtf(dx * dx + dy * dy);
                    if (dl > 1.0f) { dx /= dl; dy /= dl; } else { dx = 1.0f; dy = 0.0f; }
                    a.courierFleeX = cc.campX + dx * 1300.0f;
                    a.courierFleeY = cc.campY + dy * 1300.0f;
                    a.courierFleeUntil = now + 3000;
                    aiAxeOrderUnit(a.courier, 0x000D0012u, a.courierFleeX, a.courierFleeY, 0xFFFFFFFFu, 0xFFFFFFFFu);
                }
                aiAxeLog(L"[技巧]", L"%.1fs 小鸡在 %ls 距 %.0f（血 %.0f）→ 直线背离野点逃开", sec, cc.name, aiDist(cx, cy, cc.campX, cc.campY), clife);
                a.courierStackNext = now + 500;
            } else {
                // 只走到「离出生点 420、在小鸡这一侧」的点（指环 400 半径边上），不往野点中心走，免得冲过头贴脸（实测 332 / 176 码才切）
                float dx = cx - cc.campX, dy = cy - cc.campY;
                const float dl = sqrtf(dx * dx + dy * dy);
                if (dl > 1.0f) { dx /= dl; dy /= dl; } else { dx = 1.0f; dy = 0.0f; }
                aiAxeOrderUnit(a.courier, 0x000D0012u, cc.campX + dx * 415.0f, cc.campY + dy * 415.0f, 0xFFFFFFFFu, 0xFFFFFFFFu);
                a.courierStackNext = now + 200;
            }
        } else if (a.courierStackStep == 3) {
            // 验证：切换后 1.5s，比对切换那一刻看得见的野怪谁动了（动了 > 120 码 = 被光环拉到仇恨）
            if (a.ringCheckAt && now >= a.ringCheckAt) {
                a.ringCheckAt = 0;
                int moved = 0, gone = 0;
                for (int i = 0; i < a.ringSnapN; ++i) {
                    float hp = 0.0f, ux = 0.0f, uy = 0.0f;
                    if (!aiQueryLife(a.ringSnapH[i], &hp) || hp <= 0.405f || !aiQueryPosition(a.ringSnapH[i], &ux, &uy)) { ++gone; continue; }
                    if (aiDist(ux, uy, a.ringSnapX[i], a.ringSnapY[i]) > 120.0f) ++moved;
                }
                // 诊断（只写日志）：出生点 250 内实际还剩几只（含看不见的），比切换时少了 = 被拉走了
                int homeNow = 0;
                {
                    std::vector<uint32_t> cand;
                    {
                        std::lock_guard<std::mutex> lock(g_aiUnitMutex);
                        for (const auto &kv : g_aiUnits) if (kv.second.ownerId == 12 && kv.second.isHero != 1) cand.push_back(kv.second.handle);
                    }
                    for (uint32_t h : cand) {
                        float hp = 0.0f, ux = 0.0f, uy = 0.0f;
                        if (aiQueryLife(h, &hp) && hp > 0.405f && aiQueryPosition(h, &ux, &uy)
                            && aiDist(ux, uy, a.ringDiagCampX, a.ringDiagCampY) <= 250.0f) ++homeNow;
                    }
                }
                aiAxeLog(L"[验证]", L"切换前出生点 250 内实际 %d 只 → 1.5s 后 %d 只（%ls）", a.ringDiagHome, homeNow,
                         homeNow < a.ringDiagHome ? L"被拉走了" : L"没动");
                if (homeNow < a.ringDiagHome) {
                    // 拉成功：绿字 + 这是第几次囤（整分后 = 第 N+1 波）
                    const int waves = a.courierCampStacks[a.courierCampIdx] + 2;
                    aiMarkSay(kAiMsgOk, L"[小鸡] ✅ %ls 拉野成功（拉走 %d 只），整分后囤到 %d 波", cc.name, a.ringDiagHome - homeNow, waves);
                } else {
                    aiMarkSay(kAiMsgInfo, L"[小鸡] %ls 切换指环后野怪没动", cc.name);
                }
                const AiInventory ci2 = aiReadInventory(a.courier);
                const int rs2 = aiAxeBasiliusSlot(ci2);
                const uint32_t after = rs2 >= 0 ? ci2.types[rs2] : 0;
                aiAxeLog(L"[验证]", L"切换圣殿指环 1.5s 后：切换时看得见 %d 只，动了（被拉到） %d 只，读不到 %d 只（小鸡血 %.0f）；指环 %hs → %hs（%ls）",
                         a.ringSnapN, moved, gone, clife, codeToString(a.ringTypeBefore).c_str(), codeToString(after).c_str(),
                         (after && after != a.ringTypeBefore) ? L"切换生效" : L"没切换成功！");
            }
            // 验证（2026-11-27 用户：重点验证切换圣殿指环会不会触发拉野）：:54.5 数一次追出来的野怪
            if (sec >= 54.5f && sec < 57.0f && a.courierPullMeasured != minute) {
                a.courierPullMeasured = minute;
                int home = 0, chase = 0;
                aiAxeCountCampCreeps(cc.campX, cc.campY, &home, &chase);
                aiAxeLog(L"[验证]", L"%.1fs %ls 切换指环后：被拉出出生点的 %d 只，还在原地的 %d 只（只算看得见的；小鸡在 (%.0f, %.0f) 血 %.0f）",
                         sec, cc.name, chase, home, cx, cy, clife);
            }
            if (sec < 10.0f) {
                a.courierStackStep = 0;
                a.courierStackMinute = minute;
                // 只有上一分钟真的切换了指环才算囤了一次（没走到 400 码内 / 被石头人劝退的不算）
                if (ringSlot < 0 || a.ringSwitchMinute == minute - 1) ++a.courierCampStacks[a.courierCampIdx];
                {
                    int home = 0, chase = 0;
                    aiAxeCountCampCreeps(cc.campX, cc.campY, &home, &chase);
                    aiAxeLog(L"[验证]", L"%.1fs %ls 整分：出生点 250 内 %d 只、外面 %d 只（看得见的；出生点有怪 = 新刷出来了）", sec, cc.name, home, chase);
                }
                aiAxeLog(L"[技巧]", L"%.1fs 小鸡囤 %ls 完成（第 %d 次，血 %.0f）", sec, cc.name, a.courierCampStacks[a.courierCampIdx], clife);
                if (a.courierCampStacks[a.courierCampIdx] >= 2) {
                    a.courierCampIdx = (a.courierCampIdx + 1) % 2;
                    aiAxeLog(L"[技巧]", L"%ls 已囤满 3 波，小鸡下轮切换去囤 %ls！", cc.name, kCC[a.courierCampIdx].name);
                }
                a.courierStackNext = now + 1500;
            } else if (now < a.courierFleeUntil) {
                aiAxeOrderUnit(a.courier, 0x000D0012u, a.courierFleeX, a.courierFleeY, 0xFFFFFFFFu, 0xFFFFFFFFu);
                a.courierStackNext = now + 500;
            } else {
                if (aiDist(cx, cy, cc.pullX, cc.pullY) > 150.0f)
                    aiAxeOrderUnit(a.courier, 0x000D0012u, cc.pullX, cc.pullY, 0xFFFFFFFFu, 0xFFFFFFFFu);
                a.courierStackNext = now + 600;
            }
        }
        return;
    }
    if (now < a.courierNext) return;

    const AiInventory cinv = aiReadInventory(a.courier);
    bool cHasItem = false;
    if (cinv.valid) {
        // 小鸡自己留着的圣殿指环不算「要运的货」（否则第 1 步以为已取到货，没去储藏处就按 h085）
        const int keepSlot = (a.basiliusStep == 3) ? aiAxeBasiliusSlot(cinv) : -1;
        for (int i = 0; i < 6; ++i) if (cinv.types[i] != 0 && i != keepSlot) { cHasItem = true; break; }
    }
    float cx = 0.0f, cy = 0.0f, fx = 0.0f, fy = 0.0f;
    const bool realFountain = aiAxeCourierHome(&fx, &fy);
    // 真泉水单位：贴近 450 内才算到了（h0BV 只在泉水范围内有效）；找不到 nfoh 时沿用旧的 1400
    const bool courierNearFountain = aiQueryPosition(a.courier, &cx, &cy)
        && aiDist(cx, cy, fx, fy) < (realFountain ? 450.0f : 1400.0f);

    if (a.courierStage == 1) {
        if (cHasItem) {
            a.courierStage = 2;
            a.courierNext = now + 300;
            return;
        }
        // h0BV「收集你的物品」只在泉水范围内有效（HumanUnitStrings），小鸡送完货会停在英雄身边不会自己回家
        // （2026-11-27 实测：13:00:21 在野区按 h0BV，之后小鸡一直停在野区，恢复指环 + 速度之鞋卡在储藏处 3 分钟）→ 先叫它回泉水
        if (!courierNearFountain) {
            if (aiAxeOrderUnit(a.courier, 0x000D0012u, fx, fy, 0xFFFFFFFFu, 0xFFFFFFFFu)) {
                if (now - a.courierHomeLogAt > 20000) {
                    a.courierHomeLogAt = now;
                    aiAxeLog(L"[任务]", L"小鸡不在泉水（%.0f, %.0f），先叫它回泉水再收集储藏处物品", cx, cy);
                }
            }
            a.courierNext = now + 4000;
            return;
        }
        if (aiCourierButton(a.courier, "h0BV")) {
            a.courierStage = 2;
            a.courierNext = now + (courierNearFountain ? 1800 : 4000);
            aiAxeLog(L"[任务]", L"小鸡收集储藏处物品 (h0BV，%ls)", courierNearFountain ? L"在泉水" : L"返程中");
        } else {
            a.courierNext = now + 1500;
        }
    } else if (a.courierStage == 2) {
        if (cinv.valid && !cHasItem) {
            // 小鸡还在回泉水路上（距泉水 > 1400）：不计失败次数，每 3.5s 检查一次直到回泉水取到货！
            if (!courierNearFountain) {   // 不在泉水：回第 1 步（叫它回家，到了再按 h0BV）
                a.courierStage = 1;
                a.courierNext = now + 500;
                return;
            }
            if (++a.courierTries >= 5) {
                // 不再把储藏处当成空的（原来这里 stashHasItems=false，储藏处的货就永远没人运）：回第 1 步重新走到泉水再按
                a.courierStage = 1;
                a.courierTries = 0;
                a.courierNext = now + 3000;
                aiAxeLog(L"[任务]", L"小鸡在泉水 5 次未取到物品（距泉水 %.0f），重新走到泉水再取", aiDist(cx, cy, fx, fy));
            } else {
                a.courierStage = 1;
                a.courierNext = now + 1800;
            }
            return;
        }
        // 小鸡身上只有圣殿指环：留在小鸡身上用来囤野，不送给英雄
        if (a.basiliusStep == 2 && aiAxeBasiliusSlot(cinv) >= 0) {
            int others = 0;
            for (int i = 0; i < 6; ++i) if (cinv.types[i] != 0 && i != aiAxeBasiliusSlot(cinv)) ++others;
            if (others == 0) {
                a.basiliusStep = 3;
                a.courierStage = 0;
                a.stashHasItems = false;
                a.courierTries = 0;
                aiAxeLog(L"[任务]", L"✅ 小鸡拿到圣殿指环（格 %d），留着切换光环囤野", aiAxeBasiliusSlot(cinv) + 1);
                return;
            }
        }
        // 小鸡身上留着圣殿指环：不能按 h085（会把指环一起送给英雄）→ 第 4 步手动走到英雄身边一件件给（指环留着）
        if (a.basiliusStep == 3 && aiAxeBasiliusSlot(cinv) >= 0) {
            a.courierStage = 4;
            a.courierTries = 0;
            a.courierNext = now + 200;
            aiAxeLog(L"[任务]", L"小鸡带着圣殿指环：手动送货（不按 h085，指环留在小鸡身上）");
            return;
        }
        if (aiCourierButton(a.courier, "h085")) {
            a.courierStage = 3;
            a.stashHasItems = false;
            a.courierTries = 0;
            a.courierPaused = false;
            a.courierNext = now + 800;   // v40：每 500ms 实时巡检小鸡安全与送达，绝不 15s 盲睡让小鸡冲进野怪堆被拍死！
            aiAxeLog(L"[任务]", L"小鸡出发运送装备 (h085)");
        } else {
            a.courierNext = now + 1200;
        }
    } else if (a.courierStage == 3) {
        // v49 终极小鸡保命：① 英雄去看符（phase==4）时小鸡在野区外停等，绝不直穿 B5/E5 去河道送死；
        // ② 扫描全图可见中立野怪（不只看英雄周围 c.neutrals），小鸡自身 520 码内有野怪立刻背离撤退 500 码；
        // ③ 英雄 650 码内有野怪且小鸡在 1100 码内时原地停等
        {
            bool heroFighting = false;
            float nearCreepD = 1e9f, ncx = 0.0f, ncy = 0.0f;
            for (const AiUnitState *u : c.neutrals) {
                if (u->dist < 650.0f) heroFighting = true;
                const float dc = aiDist(cx, cy, u->x, u->y);
                if (dc < nearCreepD) { nearCreepD = dc; ncx = u->x; ncy = u->y; }
            }
            {
                std::vector<uint32_t> nh;
                {
                    std::lock_guard<std::mutex> lock(g_aiUnitMutex);
                    for (const auto &kv : g_aiUnits) if (kv.second.ownerId == 12) nh.push_back(kv.second.handle);
                }
                for (uint32_t h : nh) {
                    bool vis = false;
                    float hp = 0.0f, ux = 0.0f, uy = 0.0f;
                    if (!aiCheckUnitVisibleToLocal(h, &vis) || !vis) continue;
                    if (!aiQueryLife(h, &hp) || hp <= 0.405f || !aiQueryPosition(h, &ux, &uy)) continue;
                    const float dc = aiDist(cx, cy, ux, uy);
                    if (dc < nearCreepD) { nearCreepD = dc; ncx = ux; ncy = uy; }
                }
            }
            const float dch = aiDist(cx, cy, c.x, c.y);
            if (nearCreepD < 520.0f && cinv.valid && cHasItem) {
                a.courierPaused = true;
                float dx = cx - ncx, dy = cy - ncy;
                const float dl = sqrtf(dx * dx + dy * dy);
                if (dl > 1.0f) { dx /= dl; dy /= dl; } else { dx = -0.7f; dy = -0.7f; }
                aiAxeOrderUnit(a.courier, 0x000D0012u, cx + dx * 500.0f, cy + dy * 500.0f, 0xFFFFFFFFu, 0xFFFFFFFFu);
                a.courierNext = now + 500;
                return;
            }
            if (((heroFighting && dch < 1100.0f) || (a.phase == 4 && dch < 2600.0f)) && cinv.valid && cHasItem) {
                if (!a.courierPaused) {
                    a.courierPaused = true;
                    aiAxeOrderUnitImmediate(a.courier, 0x000D0019u);   // hold：原地停住
                    aiAxeLog(L"[小鸡]", L"%ls，小鸡停在 %.0f 码外等安全再送", a.phase == 4 ? L"英雄正在河道看符" : L"英雄正在打野", dch);
                }
                a.courierNext = now + 500;
                return;
            }
            if (a.courierPaused && (!heroFighting || dch >= 1100.0f) && a.phase != 4 && nearCreepD >= 550.0f) {
                a.courierPaused = false;
                aiCourierButton(a.courier, "h085");
                aiAxeLog(L"[小鸡]", L"安全了，小鸡继续送货");
                a.courierNext = now + 500;
                return;
            }
        }
        if (cinv.valid && !cHasItem) {
            a.courierStage = 0;
            a.courierPaused = false;
            a.salveInStash = false;
            aiAxeLog(L"[任务]", L"小鸡送货完成，立刻返回泉水待命");
            // 关键提速（v15）：送完货立刻叫小鸡回泉水待命，下次买静谧之鞋或跳刀时直接秒取秒送，省 25~30 秒！
            if (!courierNearFountain) {
                aiAxeOrderUnit(a.courier, 0x000D0012u, fx, fy, 0xFFFFFFFFu, 0xFFFFFFFFu);
            }
            if (a.stashHasItems) { a.courierStage = 1; a.courierNext = now + 1000; }
            return;
        }
        ++a.courierTries;
        if (a.courierTries >= 180) {
            a.courierStage = 0;
            a.courierPaused = false;
        } else {
            if (a.courierTries % 30 == 0) aiCourierButton(a.courier, "h085");
            a.courierNext = now + 500;
        }
    } else if (a.courierStage == 4) {
        // 手动送货：走到英雄 220 码内，把除指环以外的物品一件件给英雄（物品「给」= dropitem 指令以英雄为目标）
        if (cinv.valid && !cHasItem) {
            a.courierStage = 0;
            a.stashHasItems = false;
            aiAxeLog(L"[任务]", L"小鸡手动送货完成（圣殿指环留在小鸡身上）");
            return;
        }
        float hx = c.x, hy = c.y;
        if (aiDist(cx, cy, hx, hy) > 220.0f) {
            aiAxeOrderUnit(a.courier, 0x000D0012u, hx, hy, 0xFFFFFFFFu, 0xFFFFFFFFu);
            a.courierNext = now + 600;
            if (++a.courierTries > 200) { a.courierStage = 0; aiAxeLog(L"[任务]", L"⚠ 小鸡手动送货超时，放弃"); }
            return;
        }
        const int ringKeep = aiAxeBasiliusSlot(cinv);
        int giveSlot = -1;
        for (int i = 0; i < 6; ++i) if (cinv.types[i] != 0 && i != ringKeep) { giveSlot = i; break; }
        uint32_t i1 = 0, i2 = 0, h1 = 0, h2 = 0, hT = 0, u1 = 0, u2 = 0, uT = 0;
        if (giveSlot >= 0 && aiAxeUnitItemIds(a.courier, giveSlot, &i1, &i2)
            && aiResolveUnitObjectIds(c.hero, &h1, &h2, &hT) && aiResolveUnitObjectIds(a.courier, &u1, &u2, &uT)) {
            unsigned char buf[64] = {};
            uint32_t len = buildSelectionSwitchAction(buf, h1, h2, u1, u2, uT);
            if (aiEnqueue(buf, len)) {
                aiOrderDropItem(hx, hy, h1, h2, i1, i2);
                len = buildSelectionSwitchAction(buf, u1, u2, h1, h2, hT);
                aiEnqueue(buf, len);
                g_aiHeroSelectedTick = GetTickCount64();
                aiAxeLog(L"[任务]", L"小鸡把格 %d 的 %hs 交给英雄", giveSlot + 1, codeToString(cinv.types[giveSlot]).c_str());
            }
        }
        a.courierNext = now + 600;
    }
}

// 幻象控制：找到属于本地玩家的斧王幻象（typeId == Opgh 且 handle != hero，6.83d 幻象符持续 75s / 近战承伤 200%）。
// 派两个幻象分别去囤「英雄当前不在的区」的野点：盒外待命 → :50~:53 攻击拉仇恨（睡怪一打即醒）→ :55.5 前必出盒 → 整分汇报刷新数；
// 赶不到 :50 或剩余持续时间不够撑到整分的幻象则就地跟随英雄协战，绝不白跑或封野。
static void aiAxeTickIllusions(const AiHeroCtx &c, bool hasTranq, int minute, float sec, ULONGLONG now)
{
    AiAxeState &a = g_aiAxe;
    if (now < a.nextIlluOrder) return;
    a.nextIlluOrder = now + 600;

    uint32_t owner = 0, myPid = 0;
    if (!aiCallNative1(g_aiNativeImpl[AI_NATIVE_GET_OWNING_PLAYER], c.hero, &owner) || !owner
        || !aiCallNative1(g_aiNativeImpl[AI_NATIVE_GET_PLAYER_ID], owner, &myPid))
        return;

    uint32_t illus[4] = {};
    int illuCount = 0;
    auto addIlluCand = [&](uint32_t h) {
        if (!h || h == c.hero || illuCount >= 4) return;
        for (int k = 0; k < illuCount; ++k) if (illus[k] == h) return;
        illus[illuCount++] = h;
    };
    {
        std::lock_guard<std::mutex> lock(g_aiUnitMutex);
        for (const auto &kv : g_aiUnits) {
            const AiUnit &u = kv.second;
            if (u.handle == c.hero || u.typeId != c.heroType || u.ownerId != (int)myPid) continue;
            addIlluCand(u.handle);
        }
    }
    // 6.83d 幻象符（G1O → AIil）不走 JASS CreateUnit，不会进入 g_aiUnits；
    // 补扫 Handle2Agent 环形缓存：CUnit+0x30 == heroType 且 CUnit+0x5C bit30 (0x40000000) == IsUnitIllusion
    if (illuCount < 2) {
        const uint32_t head = g_aiHandleRingPos.load(std::memory_order_relaxed);
        for (uint32_t i = 1; i <= 2048 && illuCount < 4; ++i) {
            const AiHandleAgent &e = g_aiHandleRing[(head - i) & 8191];
            if (!e.handle || e.handle == c.hero || !e.agent || !isReadable(e.agent, 0x64)) continue;
            const uint32_t typeId = *reinterpret_cast<const uint32_t *>(static_cast<const char *>(e.agent) + 0x30);
            if (typeId != c.heroType) continue;
            const uint32_t flags = *reinterpret_cast<const uint32_t *>(static_cast<const char *>(e.agent) + 0x5C);
            if ((flags & 0x40000000u) == 0) continue;
            uint32_t uOwner = 0, uPid = 0;
            if (!aiCallNative1(g_aiNativeImpl[AI_NATIVE_GET_OWNING_PLAYER], e.handle, &uOwner) || !uOwner
                || !aiCallNative1(g_aiNativeImpl[AI_NATIVE_GET_PLAYER_ID], uOwner, &uPid) || uPid != myPid) continue;
            addIlluCand(e.handle);
        }
    }
    if (illuCount == 0) {
        for (int i = 0; i < 2; ++i) a.illu[i] = AiAxeState::IlluSlot{};
        return;
    }

    int aliveIllu = 0;
    uint32_t live[2] = {};
    float lx[2] = {}, ly[2] = {};
    for (int i = 0; i < illuCount && aliveIllu < 2; ++i) {
        float hp = 0.0f, ux = 0.0f, uy = 0.0f;
        if (aiQueryLife(illus[i], &hp) && hp > 0.405f && aiQueryPosition(illus[i], &ux, &uy)) {
            live[aliveIllu] = illus[i];
            lx[aliveIllu] = ux;
            ly[aliveIllu] = uy;
            ++aliveIllu;
        }
    }
    if (aliveIllu == 0) {
        for (int i = 0; i < 2; ++i) a.illu[i] = AiAxeState::IlluSlot{};
        return;
    }

    // 近卫 5 个候选野点（待命点与拉野出口均取自 war3hook_ai_camp_routes.inl 盒外安全点，距所有封野盒 >= 130 码）
    struct IlluCamp {
        const wchar_t *name;
        int areaIdx;       // 对应 kAiAxeAreas 下标：0=E5+B5, 1=P25(F5/W5), 2=I5
        float spawnX, spawnY;
        float waitX, waitY;
        float pullX, pullY;
    };
    static const IlluCamp kIlluCamps[] = {
        { L"I5", 2,  1584.0f, -3984.0f,  1552.0f, -5350.0f,  1552.0f, -5620.0f },
        { L"F5", 1,  -416.0f, -3584.0f,   528.0f, -3600.0f,   528.0f, -3600.0f },
        { L"W5", 1, -1056.0f, -4592.0f, -1904.0f, -3728.0f, -1936.0f, -4080.0f },
        { L"E5", 0,  3072.0f, -3712.0f,  3952.0f, -4624.0f,  3952.0f, -4624.0f },
        { L"B5", 0,  2960.0f, -5008.0f,  2576.0f, -6288.0f,  2576.0f, -6288.0f },
    };
    static const int kIlluCampCount = (int)(sizeof(kIlluCamps) / sizeof(kIlluCamps[0]));

    // 枚举本地玩家当前可见的中立野怪（严格遵守 ai-no-invisible-info，不偷窥迷雾）
    struct VisNeutral { uint32_t handle; float x, y; bool sleeping; };
    std::vector<VisNeutral> visNeutrals;
    {
        std::vector<uint32_t> cand;
        {
            std::lock_guard<std::mutex> lock(g_aiUnitMutex);
            for (const auto &kv : g_aiUnits) {
                if (kv.second.ownerId == 12) cand.push_back(kv.second.handle);
            }
        }
        for (uint32_t h : cand) {
            bool vis = false;
            if (!aiCheckUnitVisibleToLocal(h, &vis) || !vis) continue;
            float hp = 0.0f, ux = 0.0f, uy = 0.0f;
            if (!aiQueryLife(h, &hp) || hp <= 0.405f || !aiQueryPosition(h, &ux, &uy)) continue;
            bool slp = false;
            aiQueryUnitSleeping(h, &slp);
            visNeutrals.push_back({ h, ux, uy, slp });
        }
    }

    // 同步 2 个幻象槽位（保留已有句柄的 seenAt 与任务进度）
    AiAxeState::IlluSlot nextSlots[2];
    for (int i = 0; i < aliveIllu; ++i) {
        int found = -1;
        for (int j = 0; j < 2; ++j) if (a.illu[j].handle == live[i]) { found = j; break; }
        if (found >= 0) {
            nextSlots[i] = a.illu[found];
        } else {
            nextSlots[i].handle = live[i];
            nextSlots[i].seenAt = now;
        }
    }
    a.illu[0] = nextSlots[0];
    a.illu[1] = nextSlots[1];

    const float illuSpd = hasTranq ? 370.0f : 290.0f;
    const float secToPull = (sec <= 50.5f) ? (50.5f - sec) : (110.5f - sec);
    const float secToRespawn = secToPull + 10.5f;

    bool usedCamp[5] = {};
    for (int i = 0; i < aliveIllu; ++i) {
        if (a.illu[i].campIdx >= 0 && a.illu[i].campIdx < kIlluCampCount) {
            // 若英雄已经换区到该幻象负责的区，则释放该目标重新分配别的区
            if (kIlluCamps[a.illu[i].campIdx].areaIdx == a.area && a.illu[i].step <= 1) {
                a.illu[i].campIdx = -1;
                a.illu[i].step = 0;
            } else {
                usedCamp[a.illu[i].campIdx] = true;
            }
        }
    }

    for (int i = 0; i < aliveIllu; ++i) {
        AiAxeState::IlluSlot &slot = a.illu[i];
        const float remainSec = 75.0f - (float)(now - slot.seenAt) / 1000.0f;

        // 整分刷新汇报（step == 3 拉出盒后，过了 :00.5 统计盒内可见新怪并复位）
        if (slot.step == 3 && sec >= 0.5f && sec < 15.0f && slot.campIdx >= 0) {
            const IlluCamp &cp = kIlluCamps[slot.campIdx];
            int inBox = 0;
            for (const VisNeutral &vn : visNeutrals) {
                if (aiDist(vn.x, vn.y, cp.spawnX, cp.spawnY) < 900.0f && aiAxeBoxAt(vn.x, vn.y, 0.0f)) ++inBox;
            }
            aiAxeLog(L"[技巧]", L"%.1fs 幻象#%d 囤 %ls 完成（整分后盒内可见 %d 只，剩余寿命约 %.0fs）",
                     sec, i + 1, cp.name, inBox, remainSec > 0.0f ? remainSec : 0.0f);
            slot.step = 1;
            slot.aggroed = false;
            slot.pullMinute = minute;
        }

        // 未分配目标时，按「不在英雄当前区 + :50 前赶得到 + 寿命撑过整分」挑最近未占用野点
        if (slot.campIdx < 0) {
            if (remainSec >= secToRespawn + 2.0f) {
                int best = -1;
                float bestD = 1e9f;
                for (int k = 0; k < kIlluCampCount; ++k) {
                    if (usedCamp[k] || kIlluCamps[k].areaIdx == a.area) continue;
                    const float d = aiDist(lx[i], ly[i], kIlluCamps[k].waitX, kIlluCamps[k].waitY);
                    if (d / illuSpd > secToPull - 1.0f) continue;   // :50 前赶不到就不派
                    if (d < bestD) { bestD = d; best = k; }
                }
                if (best >= 0) {
                    usedCamp[best] = true;
                    slot.campIdx = best;
                    slot.step = 1;
                    slot.aggroed = false;
                    aiAxeLog(L"[技巧]", L"%.1fs 幻象#%d 派去囤他区野点 %ls（距 %.0f，预计 %.1fs 到，剩 %.0fs 寿命）",
                             sec, i + 1, kIlluCamps[best].name, bestD, bestD / illuSpd, remainSec);
                }
            }
        }

        // 无合适他区野点或快消失（撑不到下一次整分且当前没在拉）：回英雄身边协战
        if (slot.campIdx < 0 || (slot.step <= 1 && remainSec < secToRespawn + 1.0f && sec < 49.5f)) {
            if (aiDist(lx[i], ly[i], c.x, c.y) > 260.0f)
                aiAxeOrderUnit(live[i], 0x000D000Fu, c.x, c.y, 0xFFFFFFFFu, 0xFFFFFFFFu);
            continue;
        }

        const IlluCamp &cp = kIlluCamps[slot.campIdx];

        // 最高优先级封野保护：:55.5 ~ :00.5 幻象绝不能留在任何封野盒内！
        if ((sec >= 55.5f || (minute >= 1 && sec < 0.5f)) && aiAxeBoxAt(lx[i], ly[i], 20.0f) != nullptr) {
            aiAxeOrderUnit(live[i], 0x000D0012u, cp.pullX, cp.pullY, 0xFFFFFFFFu, 0xFFFFFFFFu);
            slot.step = 3;
            continue;
        }

        if (slot.step == 1) {
            if (sec >= 50.0f && sec < 53.5f && slot.pullMinute != minute) {
                slot.step = 2;
                slot.aggroed = false;
            } else {
                if (aiDist(lx[i], ly[i], cp.waitX, cp.waitY) > 160.0f)
                    aiAxeOrderUnit(live[i], 0x000D0012u, cp.waitX, cp.waitY, 0xFFFFFFFFu, 0xFFFFFFFFu);
                continue;
            }
        }

        if (slot.step == 2) {
            // 找该野点内本地可见的存活野怪（即使睡着也直接攻击叫醒拉仇恨）
            const VisNeutral *target = nullptr;
            float bestND = 1e9f;
            bool anySleep = false;
            for (const VisNeutral &vn : visNeutrals) {
                if (aiDist(vn.x, vn.y, cp.spawnX, cp.spawnY) > 650.0f) continue;
                if (vn.sleeping) anySleep = true;
                const float d = aiDist(lx[i], ly[i], vn.x, vn.y);
                if (d < bestND) { bestND = d; target = &vn; }
            }
            const bool closeEnough = (target && bestND < 260.0f) || aiDist(lx[i], ly[i], cp.spawnX, cp.spawnY) < 220.0f;
            if ((closeEnough && sec >= 51.2f) || sec >= 53.0f) {
                slot.step = 3;
                slot.aggroed = closeEnough;
                aiAxeOrderUnit(live[i], 0x000D0012u, cp.pullX, cp.pullY, 0xFFFFFFFFu, 0xFFFFFFFFu);
                aiAxeLog(L"[技巧]", L"%.1fs 幻象#%d 在 %ls 出手拉野（%ls，%ls）→ 往盒外 (%.0f, %.0f) 撤离",
                         sec, i + 1, cp.name, closeEnough ? L"已拉到仇恨" : L"超时直接出盒",
                         anySleep ? L"含睡怪已打醒" : L"醒怪追击", cp.pullX, cp.pullY);
            } else if (target) {
                uint32_t t1 = 0, t2 = 0;
                if (aiResolveUnitObjectIds(target->handle, &t1, &t2, nullptr))
                    aiAxeOrderUnit(live[i], 0x000D000Fu, target->x, target->y, t1, t2);
                else
                    aiAxeOrderUnit(live[i], 0x000D000Fu, target->x, target->y, 0xFFFFFFFFu, 0xFFFFFFFFu);
            } else {
                aiAxeOrderUnit(live[i], 0x000D000Fu, cp.spawnX, cp.spawnY, 0xFFFFFFFFu, 0xFFFFFFFFu);
            }
            continue;
        }

        if (slot.step == 3) {
            if (aiDist(lx[i], ly[i], cp.pullX, cp.pullY) > 140.0f || aiAxeBoxAt(lx[i], ly[i], 20.0f) != nullptr)
                aiAxeOrderUnit(live[i], 0x000D0012u, cp.pullX, cp.pullY, 0xFFFFFFFFu, 0xFFFFFFFFu);
        }
    }
}

static void aiTickJungleRec(ULONGLONG now);
static void aiTickAxeJungle(ULONGLONG now)
{
    aiTickJungleRec(now);   // 打野录制（-rec jungle），任务没开也录
    const int req = g_aiAxeReq.exchange(-1);
    if (req == 1) aiAxeStart(now);
    else if (req == 0) aiAxeStop(L"-task off");
    else if (req == 2) aiAxeStatus(now);
    AiAxeState &a = g_aiAxe;
    if (!a.active) return;
    if (!aiIsHostingEnabled()) { aiAxeStop(L"托管已关闭"); return; }
    if (now < a.nextOrder) {
        // 卡死诊断：下一次动作被推到 10s 以后（哪段代码把 nextOrder 设得太远）
        static ULONGLONG s_lastFarLog = 0;
        if (a.nextOrder - now > 10000 && now - s_lastFarLog > 10000) {
            s_lastFarLog = now;
            aiAxeLog(L"[诊断]", L"nextOrder 在 %llums 后（phase=%d pullStep=%d）", (unsigned long long)(a.nextOrder - now), a.phase, a.pullStep);
        }
        return;
    }

    AiHeroCtx c;
    if (!aiBuildCtx(c, 1400.0f)) return;
    if (c.lifeRatio <= 0.0f) return;   // 死了：等复活
    const AiInventory inv = aiReadInventory(c.hero);
    if (!inv.valid) return;
    float fx, fy;
    aiAxeFountain(1, &fx, &fy);
    const bool atFountain = aiDist(c.x, c.y, fx, fy) <= 1100.0f;
    const float clock = aiGameClock(now);
    aiAxeScanGolems(now);

    // ---- 拉野结果评估（整分后 1.5s）：拉过的野点出生点 300 内看得见新怪 = 刷新了 = 成功（绿）；看得见出生点却没怪 = 失败（红），
    // 下次这个野点出手推后 1s（51 → 52 → 53）；看不见出生点 = 不确定（黄）----
    if (a.pullEvalAt && now >= a.pullEvalAt) {
        a.pullEvalAt = 0;
        aiAxePullTimingLoad();
        bool changed = false;
        for (int k = 0; k < 2; ++k) {
            const int bk = a.pullBox[k];
            if (bk < 0) continue;
            const float spx = kAiStackCampRoutes[bk].spawnX, spy = kAiStackCampRoutes[bk].spawnY;
            int home = 0, chase = 0;
            aiAxeCountCampCreeps(spx, spy, &home, &chase);
            if (home > 0 && a.pullAggroOk[k]) {   // 没拉到仇恨时出生点的怪是原来那波，不算刷新
                aiMarkSay(kAiMsgOk, L"[拉野] ✅ %ls 拉野成功（:%.0f 出手，整分刷新 %d 只）", aiAxeBoxName(bk), a.pullHitUsed[k], home);
                if (!g_aiPullLocked[bk] || g_aiPullHit[bk] != a.pullHitUsed[k]) { g_aiPullHit[bk] = a.pullHitUsed[k]; g_aiPullLocked[bk] = true; changed = true; }
            } else if (!a.pullAggroOk[k] || aiPointVisible(spx, spy)) {
                float next = a.pullHitUsed[k] + 1.0f;
                if (next > 53.0f) next = 51.0f;
                aiMarkSay(kAiMsgErr, L"[拉野] ❌ %ls 拉野失败（:%.0f 出手%ls，整分没刷新）→ 下次 :%.0f", aiAxeBoxName(bk), a.pullHitUsed[k],
                          a.pullAggroOk[k] ? L"" : L"、没拉到仇恨", g_aiPullLocked[bk] ? g_aiPullHit[bk] : next);
                if (!g_aiPullLocked[bk]) { g_aiPullHit[bk] = next; changed = true; }
            } else {
                aiMarkSay(kAiMsgInfo, L"[拉野] %ls 看不到出生点，不知道有没有刷新（:%.0f 出手）", aiAxeBoxName(bk), a.pullHitUsed[k]);
            }
            a.pullBox[k] = -1;
        }
        if (changed) aiAxePullTimingSave();
    }

    // 卡死诊断：英雄 20s 没动（走动 < 40）且不在回血就记一次全部状态（2026-11-27 录像 20261127-235039：7:01~10:00 原地不动、无日志）
    {
        if (aiDist(c.x, c.y, a.heroStillX, a.heroStillY) > 40.0f) { a.heroStillX = c.x; a.heroStillY = c.y; a.heroStillSince = now; }
        else if (a.heroStillSince && now - a.heroStillSince > 20000 && !a.resting) {
            a.heroStillSince = now;
            aiAxeLog(L"[诊断]", L"英雄 20s 没动 (%.0f, %.0f)：phase=%d area=%d pullStep=%d dualStep=%d hold=%d stackAway=%d cutting=%d markCut=%d "
                     L"courierStage=%d 血 %.0f%% 区活野 %d 附近野怪 %d 选中=%llums前",
                     c.x, c.y, a.phase, a.area, a.pullStep, a.dualStep, a.holdFight ? 1 : 0, a.stackAway ? 1 : 0, a.cutting ? 1 : 0,
                     g_aiMarkCut.active ? 1 : 0, a.courierStage, c.lifeRatio * 100.0f, aiAxeAreaAlive(a.area), (int)c.neutrals.size(),
                     (unsigned long long)(GetTickCount64() - g_aiHeroSelectedTick));
        }
    }

    const int minute = clock < 0.0f ? -1 : (int)(clock / 60.0f);
    const float sec = clock < 0.0f ? 0.0f : clock - (float)minute * 60.0f;

    // 关键修复（v35）：每分钟 :01.5 野点整分刷新后，将视野外（或距英雄 > 550 码）的野点 campMem 重置为 >= 3，
    // 修复 v34 在 8:00.5 路过 I5 吃符时因 aiPointVisible 为真而跳过刷新，导致 8:39~9:00 白等 21s 的 bug！
    if (minute >= 1 && sec >= 1.5f && a.lastRespawnMinute != minute) {
        a.lastRespawnMinute = minute;
        for (size_t i = 0; i < g_aiCamps.size(); ++i) {
            const AiCamp &cp = g_aiCamps[i];
            if (aiPointVisible(cp.x, cp.y) && aiDist(c.x, c.y, cp.x, cp.y) < 550.0f) continue;
            // v29：仅跳过英雄真正站在其封野盒里的野点（原 700 码误跳导致 9:00 漏刷 E5+B5！）
            const AiStackCampRoutes *heroBox = aiAxeBoxAt(c.x, c.y, 10.0f);
            if (heroBox && aiDist(heroBox->spawnX, heroBox->spawnY, cp.x, cp.y) < 350.0f) continue;
            auto it = a.campMem.find((int)i);
            if (it == a.campMem.end() || it->second < 3) a.campMem[(int)i] = 3;
        }
    }

    // 跟踪英雄掉血时刻（喝大药前确认脱战）
    if (a.lastHeroHp > 0.0f && c.lifeRatio < a.lastHeroHp - 0.005f) a.lastHurtAt = now;
    a.lastHeroHp = c.lifeRatio;

    // 跟踪野怪掉血（修复清野误计数）
    {
        uint32_t newH[12] = {};
        float newHp[12] = {};
        int newN = 0;
        for (const AiUnitState *u : c.neutrals) {
            if (u->dist > 900.0f || newN >= 12) continue;
            for (int j = 0; j < a.trackedNeutralCount; ++j) {
                if (a.trackedNeutral[j] == u->handle && u->life < a.trackedNeutralHp[j] - 1.0f) {
                    a.lastNeutralHurtAt = now;
                    break;
                }
            }
            newH[newN] = u->handle;
            newHp[newN] = u->life;
            ++newN;
        }
        memcpy(a.trackedNeutral, newH, sizeof(newH));
        memcpy(a.trackedNeutralHp, newHp, sizeof(newHp));
        a.trackedNeutralCount = newN;
    }

    // 效率统计：死亡次数 / 空闲时间（0:30 后非战斗且静止或原地回血）
    {
        const bool deadNow = (c.lifeRatio <= 0.001f);
        if (deadNow && !a.wasHeroDead) ++a.heroDeaths;
        a.wasHeroDead = deadNow;
        if (a.lastStatsAt != 0 && clock >= 30.0f && !deadNow && !a.blinkAnnounced) {
            const ULONGLONG dt = now - a.lastStatsAt;
            if (dt > 0 && dt < 2000) {
                bool nearNeutral = false;
                for (const AiUnitState *u : c.neutrals) if (u->dist < 600.0f) { nearNeutral = true; break; }
                const float moved = aiDist(c.x, c.y, a.lastStatsX, a.lastStatsY);
                if (!nearNeutral && (a.resting || moved < 8.0f)) a.idleMs += dt;
            }
        }
        a.lastStatsAt = now;
        a.lastStatsX = c.x;
        a.lastStatsY = c.y;
    }

    // 跳刀到手即报 + 写入排行 + 10:00 定时报结果
    const bool hasBlink = aiHasItemTag(inv, AI_ITEM_BLINK) >= 0;
    if (hasBlink && !a.blinkAnnounced) {
        a.blinkAnnounced = true;
        aiAxeLog(L"[任务]", L"✅ 跳刀到手！（游戏钟 %d:%02d，清野 %d 个，等级 %d）",
                 clock < 0 ? 0 : (int)clock / 60, clock < 0 ? 0 : (int)clock % 60, a.campsCleared, c.level);
        aiAxeRecordRankNow(clock, c.level, true);
    }
    if (!a.blinkReported && clock >= 600.0f) {
        a.blinkReported = true;
        aiAxeLog(L"[任务]", L"10:00 %ls跳刀（清野 %d 个，等级 %d，金币 %u）",
                 hasBlink ? L"✅ 已出" : L"❌ 还没出", a.campsCleared, c.level, aiLocalGold());
    }

    // 静谧之鞋合成检测
    if (!a.tranqType) {
        for (int i = 0; i < 6; ++i) {
            if (aiAxeIsTranq(inv.types[i], 0)) {
                a.tranqType = inv.types[i];
                aiAxeLog(L"[任务]", L"✅ 静谧之鞋到手（%hs，游戏钟 %d:%02d），接下来攒跳刀",
                         codeToString(a.tranqType).c_str(), clock < 0 ? 0 : (int)clock / 60, clock < 0 ? 0 : (int)clock % 60);
                break;
            }
        }
    }
    if (a.watchTranq && !a.tranqType) {
        for (int i = 0; i < 6 && !a.tranqType; ++i) {
            const uint32_t t = inv.types[i];
            bool old = false;
            for (int k = 0; k < 6; ++k) old = old || (a.preTypes[k] == t);
            if (t && !old && aiAxeIsTranqId(t)) a.tranqType = t;
        }
        if (a.tranqType)
            aiAxeLog(L"[任务]", L"✅ 静谧之鞋合成（%hs，游戏钟 %d:%02d），接下来攒跳刀",
                     codeToString(a.tranqType).c_str(), clock < 0 ? 0 : (int)clock / 60, clock < 0 ? 0 : (int)clock % 60);
        if (a.tranqType || now > a.watchUntil) a.watchTranq = false;
    }

    // 实时判定是否拥有静谧之鞋（绝不因误判有鞋而原地干等）
    const bool hasTranq = (aiAxeFindTranqSlot(inv, a.tranqType) >= 0) || a.tranqOnGround || a.tranqOnCourier;

    // ---- 静谧之鞋借给小鸡回血（Gemini dota-683d-courier-basilius-stack.md：小鸡带完好静谧鞋 +12 血/s、+90 移速、不会破损）----
    {
        float ccx = 0.0f, ccy = 0.0f, cl = 0.0f;
        const bool cOk = a.courier && aiQueryLife(a.courier, &cl) && cl > 0.405f && aiQueryPosition(a.courier, &ccx, &ccy);
        uint32_t h1 = 0, h2 = 0, hT = 0, u1 = 0, u2 = 0, uT = 0;
        if (a.tranqOnCourier) {
            const int heroSlot = aiAxeFindTranqSlot(inv, a.tranqType);
            if (heroSlot >= 0) {
                a.tranqOnCourier = false;
                a.courierHealing = false;
                aiAxeLog(L"[技巧]", L"静谧之鞋已还给英雄（小鸡血 %.0f）", cl);
            } else if (!cOk) {
                a.tranqOnCourier = false;   // 小鸡死了 / 读不到：鞋没了，别卡住
                a.courierHealing = false;
                aiAxeLog(L"[技巧]", L"⚠ 小鸡读不到了，借出去的静谧之鞋可能丢了");
            } else if ((cl >= 72.0f || now - a.tranqLendAt > 15000) && now - a.courierHealOrderAt > 1200) {
                a.courierHealOrderAt = now;
                if (aiDist(ccx, ccy, c.x, c.y) > 250.0f) {
                    aiAxeOrderUnit(a.courier, 0x000D0012u, c.x, c.y, 0xFFFFFFFFu, 0xFFFFFFFFu);
                } else {
                    const AiInventory ci = aiReadInventory(a.courier);
                    int cs = -1;
                    for (int i = 0; i < 6 && ci.valid; ++i) if (aiAxeIsTranqId(ci.types[i])) { cs = i; break; }
                    uint32_t i1 = 0, i2 = 0;
                    if (cs >= 0 && aiAxeUnitItemIds(a.courier, cs, &i1, &i2)
                        && aiResolveUnitObjectIds(c.hero, &h1, &h2, &hT) && aiResolveUnitObjectIds(a.courier, &u1, &u2, &uT)) {
                        unsigned char buf[64] = {};
                        uint32_t len = buildSelectionSwitchAction(buf, h1, h2, u1, u2, uT);
                        if (aiEnqueue(buf, len)) {
                            aiOrderDropItem(c.x, c.y, h1, h2, i1, i2);
                            len = buildSelectionSwitchAction(buf, u1, u2, h1, h2, hT);
                            aiEnqueue(buf, len);
                            g_aiHeroSelectedTick = GetTickCount64();
                            aiAxeLog(L"[技巧]", L"小鸡回到 %.0f 血，把静谧之鞋还给英雄", cl);
                        }
                    }
                }
            }
        } else if (cOk && cl < 45.0f && a.courierStage == 0 && !a.tranqOnGround && clock > 0.0f) {
            const int heroSlot = aiAxeFindTranqSlot(inv, a.tranqType);
            const bool intact = heroSlot >= 0 && inv.types[heroSlot] == AI_FC("I0OG");
            bool fighting = false;
            for (const AiUnitState *u : c.neutrals) if (u->dist < 500.0f) { fighting = true; break; }
            if (intact && !fighting && c.enemyHeroes.empty() && now - a.courierHealOrderAt > 1200) {
                a.courierHealOrderAt = now;
                a.courierHealing = true;
                if (aiDist(ccx, ccy, c.x, c.y) > 250.0f) {
                    aiAxeOrderUnit(a.courier, 0x000D0012u, c.x, c.y, 0xFFFFFFFFu, 0xFFFFFFFFu);   // 小鸡过来接鞋
                } else {
                    uint32_t i1 = 0, i2 = 0;
                    if (aiItemObjectIds(heroSlot, &i1, &i2) && aiResolveUnitObjectIds(a.courier, &u1, &u2, &uT)
                        && aiSelectHero() && aiOrderDropItem(ccx, ccy, u1, u2, i1, i2)) {
                        a.tranqOnCourier = true;
                        a.tranqLendAt = now;
                        aiAxeLog(L"[技巧]", L"小鸡只剩 %.0f 血：把静谧之鞋给小鸡回血（回满再还）", cl);
                    }
                }
            }
        } else if (a.courierHealing && !a.tranqOnCourier && (!cOk || cl >= 45.0f)) {
            a.courierHealing = false;
        }
    }

    // ---- 阶段 0：出门装（逐件核对入包，确保圆盾 + 补刀斧 + 小鸡 100% 买齐！）----
    if (a.phase == 0) {
        if (!atFountain) { aiAxeMove(fx, fy); a.nextOrder = now + 2000; return; }
        if (a.openBuyPending) {
            const AiAxeBuy &b = kAiAxeOpening[a.openingIdx];
            const bool inBag = (b.type && aiCountItem(inv, b.type) > 0);
            const bool paid = (a.openGoldBefore >= aiLocalGold() + b.gold - 15);
            if (inBag || paid) {
                a.openBuyPending = false;
                a.openBuyTries = 0;
                ++a.openingIdx;
                a.nextBuy = now + 350;
            } else if (now - a.openBuyAt > 1800) {
                a.openBuyPending = false;
                if (++a.openBuyTries >= 3) {
                    aiAxeLog(L"[任务]", L"出门装 %ls 3 次未入包，跳过", b.name);
                    a.openBuyTries = 0;
                    ++a.openingIdx;
                }
            }
            return;
        }
        if (now < a.nextBuy) return;
        while (a.openingIdx < (int)(sizeof(kAiAxeOpening) / sizeof(kAiAxeOpening[0]))) {
            const AiAxeBuy &b = kAiAxeOpening[a.openingIdx];
            if (b.type && aiCountItem(inv, b.type) > 0) { ++a.openingIdx; continue; }
            const bool optional = a.openingIdx >= 3;
            if (aiLocalGold() < b.gold) {
                if (optional) { ++a.openingIdx; continue; }
                return;
            }
            a.openGoldBefore = aiLocalGold();
            if (aiAxeBuyOne(b, inv)) {
                a.openBuyPending = true;
                a.openBuyAt = now;
                return;
            }
            ++a.openingIdx;
        }
        const int cs = aiHasItemTag(inv, AI_ITEM_COURIER);
        if (!a.courierPlaced && cs >= 0) {
            if (aiUseItemNow(cs, AI_ITEM_COURIER, 0, 0, 0, 0, now)) aiAxeLog(L"[任务]", L"放出小鸡");
            a.courierPlaced = true;
            a.nextOrder = now + 1200;
            return;
        }
        a.courier = aiLaneFindCourier(c.hero);
        a.area = 0;
        if (clock < 15.0f && !a.firstRuneDone) {
            a.firstRuneDone = true;
            a.runeMinute = 0;
            a.runeSeenType = 0;
            a.phase = 4;
            a.phaseAt = now;
            aiAxeLog(L"[任务]", L"出门装买齐（补刀斧 %ls，剩 %u 金，小鸡 0x%08X），顺路抢 0:00 下路金币符",
                     aiHasItemTag(inv, AI_ITEM_QUELLING) >= 0 ? L"有" : L"无", aiLocalGold(), a.courier);
            return;
        }
        a.phase = 1;
        aiAxeLog(L"[任务]", L"出门装买齐（补刀斧 %ls，剩 %u 金，小鸡 0x%08X），去%ls",
                 aiHasItemTag(inv, AI_ITEM_QUELLING) >= 0 ? L"有" : L"无", aiLocalGold(), a.courier, kAiAxeAreas[0].name);
        return;
    }

    // 远程买装 + 小鸡运货（不打断当前打野）
    aiAxeTickCourier(c, inv, hasTranq, now);

    // 8:00 后跳刀已买出：立刻主动迎向小鸡（含取货阶段），极限缩短运送时间确保 10:00 前进物品栏！
    if (a.laterIdx >= 4 && !hasBlink && clock >= 480.0f && a.courier && a.courierStage >= 1) {
        if (aiAxeTranqPickup(c, inv, now)) { a.nextOrder = now + 400; return; }
        float cx = 0.0f, cy = 0.0f;
        if (aiQueryPosition(a.courier, &cx, &cy) && aiDist(c.x, c.y, cx, cy) > 250.0f) {
            aiAxeMove(cx, cy);
            if (now >= a.nextLog) { a.nextLog = now + 5000; aiAxeLog(L"[任务]", L"迎小鸡接跳刀（小鸡在 %.0f, %.0f）", cx, cy); }
            a.nextOrder = now + 800;
            return;
        }
    }

    // ---- 回泉水判定：零浪费！小鸡正在送大药或刚喝大药回血中时不回泉水，回泉水途中收到/喝大药或血量恢复立刻取消回城 ----
    const bool engagedAny = [&]() { for (const AiUnitState *u : c.neutrals) if (u->dist < 650.0f) return true; return false; }();
    int salveCount = 0;
    for (int i = 0; i < 6; ++i) if (inv.tags[i] == AI_ITEM_SALVE) salveCount += inv.charges[i] > 0 ? inv.charges[i] : 1;
    const bool salveIncoming = (a.courierStage >= 1 && a.salvesBought > 0 && !hasTranq);
    const bool salveActive = (a.salveUsedAt != 0 && now - a.salveUsedAt < 9500);
    const bool needFountainForBuy = (!a.courier && a.laterIdx < kAiAxeLaterCount && aiLocalGold() >= kAiAxeLater[a.laterIdx].gold && !engagedAny && c.lifeRatio < 0.40f);
    if ((a.phase == 1 || a.phase == 2) &&
        ((!hasTranq && salveCount == 0 && !salveIncoming && !salveActive && c.lifeRatio < 0.14f)
         || (hasTranq && c.lifeRatio < 0.04f && engagedAny)
         || needFountainForBuy)) {
        a.phase = 3;
        a.pullStep = 0;
        aiAxeLog(L"[打野]", L"回泉水：%ls（血 %.0f%%，金币 %u）",
                 needFountainForBuy ? L"无小鸡回家买装" : L"血太少", c.lifeRatio * 100.0f, aiLocalGold());
    }
    if (a.phase == 3) {
        // 关键修复：回泉水途中如果小鸡把大药送到背包、正在大药回血中或血量已恢复至 65%+，立刻取消回泉水继续刷！
        if (!atFountain && !needFountainForBuy && (salveCount > 0 || salveActive || c.lifeRatio >= 0.65f)) {
            a.phase = 2;
            aiAxeLog(L"[打野]", L"途中%ls（血 %.0f%%），取消回泉水继续打野！",
                     salveActive ? L"大药生效中" : (salveCount > 0 ? L"收到大药" : L"血量已恢复"), c.lifeRatio * 100.0f);
            return;
        }
        if (aiAxeTranqPickup(c, inv, now)) { a.nextOrder = now + 400; return; }
        if (!atFountain) { aiAxeMove(fx, fy); a.nextOrder = now + 1500; return; }
        if (now >= a.nextBuy && c.level < 5 && !hasTranq && salveCount < 1 && a.salvesBought < 1 && aiLocalGold() >= 110) {
            if (aiAxeBuyOne(kAiAxeOpening[3], inv)) { ++a.salvesBought; a.nextBuy = now + 800; return; }
        }
        if (now >= a.nextBuy && !hasTranq && a.laterIdx >= 3 && aiCountItem(inv, "I04U") == 0 && aiLocalGold() >= 200) {
            if (aiAxeBuyOne(kAiAxeLater[0], inv)) {
                for (int i = 0; i < 6; ++i) a.preTypes[i] = inv.types[i];
                a.watchTranq = true;
                a.watchUntil = now + 4000;
                a.nextBuy = now + 800;
                return;
            }
        }
        if (now >= a.nextBuy && a.laterIdx < kAiAxeLaterCount) {
            const AiAxeBuy &b = kAiAxeLater[a.laterIdx];
            if (a.laterIdx == 2) { for (int i = 0; i < 6; ++i) a.preTypes[i] = inv.types[i]; }
            if (aiAxeBuyOne(b, inv)) {
                if (a.laterIdx == 2) { a.watchTranq = true; a.watchUntil = now + 4000; }
                ++a.laterIdx;
                a.nextBuy = now + 800;
                return;
            }
        }
        if (c.lifeRatio < 0.90f) return;
        a.phase = 1;
        aiAxeLog(L"[打野]", L"补满，回去打野（等级 %d）", c.level);
        return;
    }

    // ---- 看符（v34：0:00 金币符必抢；偶数分准点 1:56/3:56/5:56/7:56 或 :00~:14，E5+B5 与 I5 均可顺路抢符，不再漏吃 2/4/6/8 分金币符！）----
    // 2026-11-27 用户：「在 1 分 51 秒就可以提前去看符，每两分钟提前去看符文，在 51 秒就可以去了」→ 奇数分 :51 起出发，到符点等偶数分刷符
    const bool preEvenRune = (minute >= 1 && (minute % 2) == 1 && sec >= 51.0f && clock < 540.0f);
    const bool onEvenRune  = (minute >= 2 && (minute % 2) == 0 && sec < 14.0f && clock < 525.0f);
    const int runeRound = preEvenRune ? (minute + 1) : (minute - (minute % 2));
    if (a.phase == 2 && (a.area == 0 || a.area == 2 || preEvenRune) && a.pullStep == 0 && a.dualStep == 0 && clock < 595.0f
        && a.runeMinute != runeRound && (!engagedAny || preEvenRune) && c.lifeRatio >= 0.35f
        && (preEvenRune || onEvenRune || (a.area == 0 && minute >= 2 && sec < 44.0f && aiAxeAreaAlive(0) == 0))) {
        a.runeMinute = runeRound;
        a.runeSeenType = 0;
        a.holdFight = false;
        a.phase = 4;
        a.phaseAt = now;
        aiAxeLog(L"[技巧]", L"%d:%02.0f 准点抢下路符 (%.0f, %.0f)", minute, sec, kAiAxeRuneLookX, kAiAxeRuneLookY);
    }
    if (a.phase == 4) {
        if (aiAxeTranqPickup(c, inv, now)) { a.nextOrder = now + 400; return; }
        auto back = [&](const wchar_t *why) {
            aiAxeLog(L"[技巧]", L"看符：%ls，回去打野", why);
            a.holdFight = false;
            a.phase = (a.runeMinute == 0) ? 1 : 2;
        };
        if (a.runeMinute == 0 && clock >= 22.0f) { back(L"快 0:30 刷野了"); return; }
        for (const AiUnitState *eh : c.enemyHeroes) {
            if (eh->dist < 700.0f) { back(L"河道有敌方英雄"); return; }
        }
        AiGroundItem it;
        const bool vis = aiFindVisibleRune(kAiRuneX[1], kAiRuneY[1], &it);
        if (vis) {
            const int rune = aiRuneFromItem(it.type);
            a.runeSeenX = it.x; a.runeSeenY = it.y;
            if (!a.runeSeenType) {
                a.runeSeenType = it.type;
                aiAxeLog(L"[技巧]", L"看到%ls符 (%.0f, %.0f)", kAiRuneNames[rune], it.x, it.y);
            }
            const bool want = rune == AI_RUNE_DD || rune == AI_RUNE_HASTE || rune == AI_RUNE_REGEN
                              || rune == AI_RUNE_ILLUSION || rune == AI_RUNE_BOUNTY;
            if (!want) { back(L"这个符对打野没用，不吃"); return; }
            if (aiSelectHero(nullptr, nullptr, true)) aiOrderTarget(0x000D0003u, it.x, it.y, it.obj1, it.obj2);
            a.nextOrder = now + 700;
            return;
        }
        // 看见过、现在看不见：离得远是视野丢了（2026-11-27 实测 1800 码外看到金币符，0.7s 后就记成「吃到」），走过去；
        // 300 码内消失才算吃到 / 被别人吃了
        if (a.runeSeenType && aiDist(c.x, c.y, a.runeSeenX, a.runeSeenY) > 300.0f) {
            aiAxeMove(a.runeSeenX, a.runeSeenY);
            a.nextOrder = now + 500;
            return;
        }
        if (a.runeSeenType) {
            const int rIdx = aiRuneFromItem(a.runeSeenType);
            if (rIdx >= 1 && rIdx <= 6) ++a.runeCounts[rIdx];
            wchar_t why[64];
            swprintf_s(why, L"吃到%ls符", kAiRuneNames[rIdx]);
            back(why);
            return;
        }
        const float lookX = (a.runeMinute == 0 || preEvenRune || onEvenRune) ? 2850.0f : kAiAxeRuneLookX;
        const float lookY = (a.runeMinute == 0 || preEvenRune || onEvenRune) ? -2950.0f : kAiAxeRuneLookY;
        if (aiDist(c.x, c.y, lookX, lookY) < 220.0f) {
            if (a.runeMinute == 0 && clock < 3.0f) { a.nextOrder = now + 400; return; }
            if (a.runeMinute > 0 && clock < (float)a.runeMinute * 60.0f + 1.2f) { a.nextOrder = now + 350; return; }
            if (now - a.phaseAt > 800) { back(L"下路没有符"); return; }
        }
        // 超时从「刷符时刻」算：提前去等符（:51 出发 / 低血离开野怪 :30 就去）不能在刷符前就放弃（实测 1:52 超时，符 2:00 才刷）
        if (a.runeMinute > 0 && now - a.phaseAt > 18000 && clock > (float)a.runeMinute * 60.0f + 4.0f) { back(L"超时"); return; }
        // 只对本分钟内顺路看符的（runeMinute == 当前偶数分）：:44 回去拉野；奇数分 :51 提前去的不回
        if (a.runeMinute > 0 && a.runeMinute == minute && sec >= 44.0f && sec < 55.0f) { back(L"快 :47.5 拉野了"); return; }
        aiAxeMove(lookX, lookY);
        a.nextOrder = now + 900;
        return;
    }

    // ---- 紧急保护静谧之鞋：1200 码内有敌方英雄且鞋在地上，最高优先级立刻捡回！----
    bool enemyHeroNear1200 = false, enemyHeroNear1400 = false, enemyHeroNear700 = false;
    for (const AiUnitState *eh : c.enemyHeroes) {
        if (eh->dist < 1200.0f) enemyHeroNear1200 = true;
        if (eh->dist < 1400.0f) enemyHeroNear1400 = true;
        if (eh->dist < 700.0f) enemyHeroNear700 = true;
    }
    if (a.tranqOnGround && enemyHeroNear1200) {
        if (aiAxeTranqPickup(c, inv, now)) {
            if (now >= a.nextLog) { a.nextLog = now + 4000; aiAxeLog(L"[技巧]", L"附近出现敌方英雄，立刻优先捡回静谧之鞋！"); }
            a.nextOrder = now + 350;
            return;
        }
    }

    // ---- 阶段 1 / 2：去打野区、打野（打架中绝不中途换区！）----
    // ---- 空档去囤野（2026-11-27 用户：「你为何要等野怪出来？在等待的时间为何不去囤野？」「任何时候都可以囤野，
    // 5 级才去打囤的野」）：当前区清空、没在打，就去离得最近的、现在不打的区（I5 / P25）站着，:50~:53 把野拉出盒，
    // 整分刷新后回原来的区。:50 前走得到才去 ----
    if (!a.stackAway && a.phase == 2 && a.pullStep == 0 && a.dualStep == 0 && !a.holdFight
        && sec >= 5.0f && sec < 44.0f && a.stackAwayMinute != minute   // 不等到 :20（用户：不要原地停留）
        && c.lifeRatio >= 0.45f && now - a.lastHurtAt > 2500 && !enemyHeroNear700 && aiAxeAreaAlive(a.area) == 0) {
        const float spd = hasTranq ? 390.0f : 300.0f;
        int best = -1;
        float bestD = 1e9f;
        for (int i = 0; i < kAiAxeAreaCount; ++i) {
            if (i == a.area || i != 2 || aiAxeAreaAlive(i) <= 0) continue;   // v22：英雄空档只近处囤 I5，绝不跨图 3600 码去 P25（交给小鸡！）
            if (aiAxeAreaAllowed(i, c, hasTranq)) continue;   // 现在打得了的区交给换区去打，不只囤
            if (a.courierCampStacks[0] >= 1) continue;        // 小鸡已在囤 I5，英雄不重复去
            int i5c[2]; aiAxeAreaCamps(2, i5c);
            if (aiAxeCampAlive(i5c[0]) > 4) continue;
            const float d = aiDist(c.x, c.y, kAiAxeAreas[i].standX, kAiAxeAreas[i].standY);
            if (sec + d / spd > 49.0f) continue;   // :50 前走不到
            if (d < bestD) { bestD = d; best = i; }
        }
        if (best >= 0) {
            a.stackAway = true;
            a.stackAwayMinute = minute;
            a.stackFromArea = a.area;
            aiAxeLog(L"[技巧]", L"%.0fs %ls清空，空档去囤 %ls（:50~:53 拉出盒，只拉不打）", sec, kAiAxeAreas[a.area].name, kAiAxeAreas[best].name);
            a.area = best;
            a.phase = 2;
            a.lastAlive[0] = a.lastAlive[1] = -1;
        }
    }
    if (a.stackAway && a.pullStep == 0) {
        if (sec >= 15.0f && sec < 47.5f) {
            // 等的位置：I5 用 (2450, -4400)（I5 盒、E5 盒都在外面，离 I5 ~900）；其它区用站位（在两个盒外）
            float wx = kAiAxeAreas[a.area].standX, wy = kAiAxeAreas[a.area].standY;
            if (a.area == 2) { wx = 2450.0f; wy = -4400.0f; }
            if (aiDist(c.x, c.y, wx, wy) > 120.0f) aiAxeMove(wx, wy);
            a.nextOrder = now + 400;
            return;
        }
        if (sec < 15.0f) {   // 没拉成（保险）：回原来的区
            a.stackAway = false;
            a.area = a.stackFromArea;
            a.phase = 1;
            a.phaseAt = now;
        }
    }

    if (a.pullStep == 0 && a.dualStep == 0 && !engagedAny && !a.stackAway) {
        const int area = aiAxePickArea(c, hasTranq, sec);
        if (area != a.area) {
            if (aiAxeTranqPickup(c, inv, now)) { a.nextOrder = now + 400; return; }
            aiAxeLog(L"[打野]", L"换区：%ls → %ls（等级 %d）", kAiAxeAreas[a.area].name, kAiAxeAreas[area].name, c.level);
            a.area = area;
            a.lastAlive[0] = a.lastAlive[1] = -1;
            a.phase = 1;
            a.phaseAt = now;
        }
    }
    const AiAxeArea &A = kAiAxeAreas[a.area];
    float sx = A.standX, sy = A.standY;
    aiAxeSafeStand(&sx, &sy);
    int ci[2];
    aiAxeAreaCamps(a.area, ci);

    // 幻象控制（6.83d 幻象符：双幻象分别去囤英雄不在的区的野点，:50~:53 拉仇恨出盒，不封野）
    aiAxeTickIllusions(c, hasTranq, minute, sec, now);

    // 4 级起加点顺序加上战斗饥渴（W）：4 级点 1 级 W（用户 2026-11-27：3 级不学 2 技能，改 4 级学）
    // 2026-11-28 用户：「取消加 2 技能，主加 3 技能」→ 全程 "314"，不学 2 技能战斗饥渴

    // 清野计数：野点存活从 >0 变 0、英雄 700 码内、且最近 10s 有野怪掉血；清完立刻触发捡鞋！
    bool justClearedCamp = false;
    for (int k = 0; k < 2; ++k) {
        if (ci[k] < 0 || ci[k] >= (int)g_aiCamps.size()) continue;
        const int alive = g_aiCamps[ci[k]].alive;
        if (a.lastAlive[k] > 0 && alive == 0
            && aiDist(c.x, c.y, g_aiCamps[ci[k]].x, g_aiCamps[ci[k]].y) < 700.0f
            && (now - a.lastNeutralHurtAt < 10000)) {
            ++a.campsCleared;
            justClearedCamp = true;
            // 英雄清掉小鸡囤的野点：计数清零，小鸡可以重新开始囤这个野点
            if (a.area == 1 && a.courierCampStacks[0] > 0) { aiAxeLog(L"[打野]", L"F5 囤的 %d 波清完，小鸡重新开始囤", a.courierCampStacks[0] + 1); a.courierCampStacks[0] = 0; }
            if (a.area == 2 && a.courierCampStacks[1] > 0) { aiAxeLog(L"[打野]", L"I5 囤的 %d 波清完，小鸡重新开始囤", a.courierCampStacks[1] + 1); a.courierCampStacks[1] = 0; }
            if (a.area == 1) a.courierCampStacks[0] = 0;
            else if (a.area == 2) a.courierCampStacks[1] = 0;
            aiAxeLog(L"[打野]", L"✅ 清完野点 #%d（第 %d 个，等级 %d，血 %.0f%%，金币 %u）", ci[k], a.campsCleared, c.level,
                     c.lifeRatio * 100.0f, aiLocalGold());
        }
        a.lastAlive[k] = alive;
    }

    // 关键修复：每清完一波野怪或 380 码内已无野怪，立刻捡回静谧之鞋（防被抢 + 立刻回血加速）
    // ---- 整分刷新保护（最高优先，压过打架 / 拉野 / 捡鞋 / 回血）：:55.5 ~ :00.4 英雄不能在任何野点的封野盒里 ----
    // 2026-11-26 用户：「拉双野的时候不要去干扰其它野点的野怪生成……只要英雄或者其他单位进入这个范围，就会阻止野怪的产生」。
    // 实测（录像 20261126-233501）：1:00 / 2:00 英雄停在 I5 盒里（E5+B5 的拉野点 (2050,-4864) 在 I5 盒内）、5:00 在 F5 盒里、
    // 10:00 在 E5 盒里 → 这几分钟那个野点不刷。原来的「:56.5 出盒」写在后面，打架 / 拉野 / 回血先 return 就走不到。
    // 野怪跟着英雄走，英雄出盒也就把它们带出盒。
    // 血低还被野怪贴着打时不出盒：边走边挨打不还手会被打死（2026-11-27 实测 P25 打 W5 大野，:55.7 / :58.5 两次出盒，
    // 血 13% → 4% 回泉水）。这时野点自己的怪还活着，本来就不会刷新，先打完保命
    bool guardClose = false;
    for (const AiUnitState *u : c.neutrals) if (u->dist < 300.0f) { guardClose = true; break; }
    // pullStep == 3 已经在往盒外拉野点跑，绝不被封野保护改道；9:30~10:00 跳刀最后冲刺期也不再被封野保护打断清野！
    const bool guardSkip = (guardClose && c.lifeRatio < 0.45f) || (a.pullStep == 3) || (!hasBlink && clock >= 570.0f);
    if ((sec >= 55.5f || (minute >= 1 && sec < 0.4f)) && !guardSkip && aiAxeBoxAt(c.x, c.y, 30.0f)) {
        float ox = c.x, oy = c.y;
        aiAxeSafeStand(&ox, &oy);   // 挪到最近的盒边外 120（盒子挨着时连挪几次）
        if (aiAxeBoxAt(ox, oy, 30.0f)) { ox = sx; oy = sy; }
        aiAxeMove(ox, oy);
        if (now >= a.nextBoxLog) {
            a.nextBoxLog = now + 3000;
            const AiStackCampRoutes *b = aiAxeBoxAt(c.x, c.y, 30.0f);
            aiAxeLog(L"[技巧]", L"%.1fs 在野点 (%.0f, %.0f) 的封野盒里 → 出盒到 (%.0f, %.0f)，不挡整分刷新", sec,
                     b ? b->spawnX : 0.0f, b ? b->spawnY : 0.0f, ox, oy);
        }
        a.nextOrder = now + 400;
        return;
    }
    // 出盒后贴着盒边：原地保持（hold），打得到的照打，但不再追进盒里（实测 :55.8 出盒、:59.2 又被打架逻辑 / 自动攻击带回 F5 盒里）
    if ((sec >= 55.5f || (minute >= 1 && sec < 0.4f)) && !guardSkip && aiAxeBoxAt(c.x, c.y, 250.0f)) {
        if (a.holdMinute != minute || now >= a.holdReissueAt) {
            a.holdMinute = minute;
            a.holdReissueAt = now + 1500;
            if (aiSelectHero()) aiOrderImmediate(0x000D0019u);   // hold：停住、不追怪（同 war3hook_ai_tactics.inl）
        }
        a.nextOrder = now + 300;
        return;
    }

    const bool meleeAny = [&]() { for (const AiUnitState *u : c.neutrals) if (u->dist < 620.0f) return true; return false; }();
    // 关键修复（v34）：必须等 620 码内（超过远程野怪 600 射程）无任何野怪才捡静谧之鞋！配合 430 码丢鞋形成 190 码迟滞带，彻底杜绝 v33 碎鞋 7 次（200s 失效）！
    if (a.tranqOnGround && a.pullStep == 0 && a.dualStep == 0 && !meleeAny && now - a.lastHurtAt >= 1200) {
        if (aiAxeTranqPickup(c, inv, now)) { a.nextOrder = now + 350; return; }
    }

    if (a.phase == 1) {
        // 正在砍路上的树：让它砍完（下面的移动命令会打断砍树）
        if (a.cutting && g_aiMarkCut.active) return;
        a.cutting = false;
        if (aiAxeTranqPickup(c, inv, now)) { a.nextOrder = now + 400; return; }
        // v32：转场 I5 且 < :50 时直奔野点南沿 (1650, -4300)，不再绕到 1350 码外的 (1653, -5336) 站位白跑 U 型弯！
        const float goX = (a.area == 2 && sec < 50.0f) ? 1650.0f : sx;
        const float goY = (a.area == 2 && sec < 50.0f) ? -4300.0f : sy;
        const float distToStand = aiDist(c.x, c.y, goX, goY);
        if (!a.areaTreesCut[a.area] && distToStand <= 650.0f && sec < 42.0f && c.lifeRatio >= 0.50f) {
            a.areaTreesCut[a.area] = true;
            if (aiAxeStartCutTrees(a.area, inv)) { a.cutting = true; a.phase = 2; return; }
        }
        // 2026-11-27 用户：「新长出来的树你也不砍，你非要绕过去再砍」—— 走路途中 600 码内、前面路上有长回来的关键树就先砍（每 1s 扫一次）
        if (distToStand > 550.0f && now >= a.nextMarkScan && c.lifeRatio >= 0.30f && aiHasItemTag(inv, AI_ITEM_QUELLING) >= 0) {
            a.nextMarkScan = now + 1000;
            if (aiAxeCutNearMarkedTree(c.x, c.y, true, goX, goY)) { a.cutting = true; a.nextOrder = now + 300; return; }
        }
        if (distToStand > 550.0f && (now - a.phaseAt < 18000 || distToStand > 900.0f)) {
            aiAxeMove(goX, goY);
            a.nextOrder = now + 350;
            return;
        }
        a.phase = 2;
        aiAxeLog(L"[打野]", L"到%ls站位附近 (%.0f, %.0f，距目标 %.0f)", A.name, c.x, c.y, distToStand);
    }

    // 到区里立刻用补刀斧砍开双野通道树（直接按坐标扫描，不依赖 tree_marks.txt）
    if (!a.areaTreesCut[a.area] && !engagedAny && a.pullStep == 0 && sec < 42.0f && c.lifeRatio >= 0.50f) {
        a.areaTreesCut[a.area] = true;
        if (aiAxeStartCutTrees(a.area, inv)) { a.cutting = true; return; }
    }
    if (a.cutting) {
        if (g_aiMarkCut.active && !engagedAny && sec < 46.0f && a.pullStep == 0) return;
        a.cutting = false;
    }
    // 身边 600 码内有长回来的标记树：不在打架 / 拉野、:44 前、血 >= 40%、有补刀斧 → 砍掉（每 2s 扫一次）
    if (!a.cutting && !engagedAny && a.pullStep == 0 && a.dualStep == 0 && sec < 44.0f && c.lifeRatio >= 0.40f
        && now >= a.nextMarkScan && aiHasItemTag(inv, AI_ITEM_QUELLING) >= 0) {
        a.nextMarkScan = now + 2000;
        if (aiAxeCutNearMarkedTree(c.x, c.y)) { a.cutting = true; return; }
    }

    // 区里的野怪（看得见的）
    const AiUnitState *best = nullptr, *nearest = nullptr;
    const AiUnitState *nearestIn[2] = { nullptr, nullptr };
    for (const AiUnitState *u : c.neutrals) {
        auto it = g_aiNeutralCamp.find(u->handle);
        if (it == g_aiNeutralCamp.end()) continue;
        int k = -1;
        for (int j = 0; j < 2; ++j) if (ci[j] >= 0 && it->second == ci[j]) k = j;
        if (k < 0) continue;
        if (!nearest || u->dist < nearest->dist) nearest = u;
        if (!nearestIn[k] || u->dist < nearestIn[k]->dist) nearestIn[k] = u;
        if (u->dist <= 700.0f && (!best || u->life < best->life)) best = u;
    }

    // 回血点：离本区所有野点 >= 750（脱离仇恨、不惹野），不在任何封野盒里，离站位近。
    // 2026-11-27 用户：「很多时候我看你在那里晃，不知道你在晃什么」—— 录像 20261127-203821 3:15~4:45：低血撤退往泉水跑
    // (fx, fy) 跑到 I5 南边 (920, -5587)，脱战后「在站位回血」又走回站位（离 B5 只有 144 码），被 B5 再打 → 再往泉水跑，来回 1 分 45 秒
    // 一个野没清。现在撤退和回血都去同一个回血点，不再往泉水跑
    // 回血点（v42：I5 回血点由 (1653, -5600) 迁至 (1950, -4650)，仍在封野盒外但离 I5 近 950 码，每次回血省 6~10s！）
    float restX = sx, restY = sy;
    {
        static const float kRest[3][2] = { { 2450.0f, -4400.0f }, { -200.0f, -4450.0f }, { 1950.0f, -4650.0f } };
        if (a.area >= 0 && a.area < 3) { restX = kRest[a.area][0]; restY = kRest[a.area][1]; }
    }

    // 血太少撤回站位：有静谧之鞋 20% 提前脱战捡鞋回血；无鞋等大药时 22% 脱战等小鸡送药
    // P25 有 W5 大野（1100 血）：v13 实测 6 级 44% 血开打 W5 → 19% 撤回 → 2% 回泉水 → 撤回线提到 28%
    const bool bigArea = (a.area == 1 || a.area == 2);   // P25（W5）和 I5（大野）
    const float retreatHp = hasTranq ? (bigArea ? (c.level < 6 ? 0.30f : 0.22f) : 0.16f) : (c.level < 4 ? 0.28f : 0.20f);
    if (c.lifeRatio < retreatHp && engagedAny && a.pullStep == 0) {
        a.holdFight = false;
        // v40：低血撤退时仅在脱战（!meleeAny）且脚边 280 码内有丢下的静谧之鞋才捡，避免在野怪攻击中捡鞋秒破 I0OI 拖慢 13s！
        if (a.tranqOnGround && !meleeAny && aiDist(c.x, c.y, a.tranqX, a.tranqY) < 280.0f) {
            aiAxeTranqPickup(c, inv, now);
        } else {
            // 2026-11-27 用户：「血量太低时，直接远离野怪，你被野怪追着打死了（此时你可以选择去看符）」
            // 录像 20261127-220520：1:15 撤到回血点 (2459, -4403) 原地站着，被追来的野怪从 21% 打到死。
            // 现在：往「背离身边野怪」的方向跑 700 码（不站着等）；偶数分前后有符可看就直接去符点（9:00 后专心冲跳刀不等 10:00 符）
            float ax = 0.0f, ay = 0.0f;
            int an = 0;
            for (const AiUnitState *u : c.neutrals) if (u->dist < 900.0f) { ax += u->x; ay += u->y; ++an; }
            const bool runeSoon = ((minute % 2) == 1 && sec >= 30.0f) || ((minute % 2) == 0 && minute >= 2 && sec < 20.0f);
            const int round = ((minute % 2) == 1) ? minute + 1 : minute;
            if (runeSoon && a.runeMinute != round && clock < 540.0f) {
                a.runeMinute = round;
                a.runeSeenType = 0;
                a.holdFight = false;
                a.phase = 4;
                a.phaseAt = now;
                aiAxeLog(L"[打野]", L"血 %.0f%%：离开野怪，顺路去看符", c.lifeRatio * 100.0f);
                aiAxeMove(kAiAxeRuneLookX, kAiAxeRuneLookY);
                a.nextOrder = now + 600;
                return;
            }
            if (an > 0) {
                ax /= (float)an; ay /= (float)an;
                float dx = c.x - ax, dy = c.y - ay;
                const float dl = sqrtf(dx * dx + dy * dy);
                if (dl > 1.0f) { dx /= dl; dy /= dl; } else { dx = (fx - c.x); dy = (fy - c.y); const float l2 = sqrtf(dx * dx + dy * dy); dx /= l2; dy /= l2; }
                aiAxeMove(c.x + dx * 700.0f, c.y + dy * 700.0f);
            } else {
                aiAxeMove(restX, restY);
            }
        }
        if (!a.resting) aiAxeLog(L"[打野]", L"血 %.0f%%，撤到回血点 (%.0f, %.0f) %ls", c.lifeRatio * 100.0f, restX, restY,
                                 hasTranq ? L"捡鞋回血" : (salveIncoming ? L"等小鸡大药" : L"喝药/回血"));
        a.resting = true;
        a.nextOrder = now + 700;
        return;
    }

    // 不在打架、血不到 55%：立刻喝大药（自记 12s 冷却 + 脱战 1.5s）
    if (!engagedAny && c.lifeRatio < 0.60f && now - a.salveUsedAt >= 12000 && now - a.lastHurtAt >= 1500) {
        const int salve = aiHasItemTag(inv, AI_ITEM_SALVE);
        if (salve >= 0 && now >= g_aiItemReadyAt[AI_ITEM_SALVE]
            && aiUseItemNow(salve, AI_ITEM_SALVE, 2, c.x, c.y, c.hero, now)) {
            a.salveUsedAt = now;
            aiAxeLog(L"[打野]", L"喝大药（血 %.0f%%）", c.lifeRatio * 100.0f);
            a.nextOrder = now + 800;
            return;
        }
    }

    // 不在打架、血不多：在站位捡鞋回血（v42：收紧 I5 原地干等门槛 35%→28%、目标 50%→42%，靠跑路 12HP/s 自然回血大幅压低空闲时间）
    if (!engagedAny && a.pullStep == 0 && (a.resting || (hasTranq && c.lifeRatio < (bigArea ? 0.28f : 0.20f)) || (salveIncoming && c.lifeRatio < 0.25f))) {
        if (aiAxeTranqPickup(c, inv, now)) { a.nextOrder = now + 400; return; }
        const bool salveActive = (now - a.salveUsedAt < 9000);
        const float need = (sec >= 44.0f && sec < 54.0f) ? 0.34f : (salveActive ? 0.72f : (hasTranq ? (bigArea ? (c.level >= 6 ? 0.42f : 0.46f) : 0.36f) : 0.40f));
        if (c.lifeRatio < need && (hasTranq || salveActive || salveIncoming)) {
            if (aiDist(c.x, c.y, restX, restY) > 120.0f) aiAxeMove(restX, restY);
            if (!a.resting) aiAxeLog(L"[打野]", L"在回血点 (%.0f, %.0f) 回血（血 %.0f%%，目标 %.0f%%）", restX, restY, c.lifeRatio * 100.0f, need * 100.0f);
            a.resting = true;
            a.nextOrder = now + 800;
            return;
        }
        a.resting = false;
    }

    // ---- :47.5 ~ :00.5 可靠拉野（单拉 / 双拉）：先接近，确认打中/拉到仇恨才跑，拉出盒后停盒外等到整分刷新 ----
    // 快打死的野不拉：:47.5 时身边正在打的野怪剩余血量，按斧王粗估 DPS 到 :57 前打得完 → 这分钟不拉，先打死让野点空出来整分刷新。
    // 2026-11-27 实测：I5 最后 1 只 ndtw 剩 500/1100 血，:47.5 被拉出盒（没囤到野、还挡住刷新），之后血低换区把它丢下，白跑 50s
    if (a.pullStep == 0 && minute >= 0 && sec >= 47.5f && sec < 51.5f && a.pullMinute != minute && engagedAny) {
        float hpLeft = 0.0f;
        int fighting = 0;
        for (const AiUnitState *u : c.neutrals) if (u->dist < 500.0f && u->life > 0.405f) { hpLeft += u->life; ++fighting; }
        // 保守估：普攻 + 反击螺旋按 35 + 6×等级（2026-11-27 实测 7 级 910 血一只，按旧估 101/s 判「打得完」，
        // :56.6 还没死、还得出盒不封野 → 野点没刷新）；而且要 :55 前打完，留时间出盒
        const float dps = 30.0f + 5.0f * (float)(c.level > 0 ? c.level : 1);
        if (fighting > 0 && hpLeft <= 220.0f && hpLeft <= dps * (55.0f - sec)) {
            a.pullMinute = minute;
            aiAxeLog(L"[技巧]", L"%.1fs 身边 %d 只野怪剩 %.0f 血，%.0f 秒内打得完 → 这分钟不拉野，先打死等刷新",
                     sec, fighting, hpLeft, 55.0f - sec);
        }
    }
    // 囤野门槛（2026-11-27 实测）：2~3 级囤一波，整分打两波血掉到 20% 撤回两次；5 级在 P25 双拉，血 16%→8% 差点死、
    // 一个野点打了 81s。6 级起有静谧之鞋囤单野才划算，7 级起才双拉；之前只清不拉（也合用户「5 级前只打小野」）
    // P25 不囤野：W5 是大野（1100 血的人马酋长 / 黑暗巨魔首领），7 级双拉实测血掉到 3% 回泉水（2026-11-27）
    // 8:45 后冲刺跳刀期不再拉野囤野，全力清光手头野怪立刻买跳刀！
    const bool blinkSprint = (!hasBlink && clock >= 525.0f);
    if (a.pullStep == 0 && !blinkSprint && minute >= 0 && sec >= 47.5f && sec < 51.5f && a.pullMinute != minute && c.lifeRatio >= 0.35f
        && !((minute % 2) == 1 && clock < 590.0f)   // 奇数分 :51 要去看符（2026-11-27 用户），这分钟不拉野
        // 2026-11-27 用户：「为何只有 5 级才能囤野？任何时候都可以囤野，只要打得过，小野随时都可以囤」——
        // 野点整分只在盒里没怪时刷新：:47.5 盒里还有没打完的就拉出去，整分照样刷新，不白丢一波。
        // E5+B5（小野）任何等级、血 >= 40%（有鞋 30%）；P25（W5 大野）要有鞋且血 >= 60%
        // 1~2 级囤野要血 >= 75%：实测 2 级 :47.5 拉了打两波 → 21% 等小鸡送大药 43s（静谧之鞋晚到 5:08）
        // 1 级不拉野：先稳清 B5 0:44 升 2 级（v15 1 级拉 B5 导致 2 级拖到 1:17），2 级起随时囤野
        && ((a.area == 0 && c.level >= 2 && c.lifeRatio >= (hasTranq ? 0.30f : (c.level < 3 ? 0.50f : 0.40f)))
            || (a.area == 1 && hasTranq && c.lifeRatio >= 0.55f)
            || (a.area == 2 && hasTranq && c.lifeRatio >= 0.45f)
            || (a.stackAway && c.level >= 2 && c.lifeRatio >= 0.40f))) {
        int aliveCnt = 0, singleK = -1;
        for (int k = 0; k < 2; ++k) {
            if (aiAxeCampAlive(ci[k]) > 0) {
                ++aliveCnt;
                singleK = k;
            }
        }
        // 2026-11-27 用户：两边双野一起拉过来 hold 住囤四波 → E5+B5 6 级起就双拉；拉回来后 hold 住打（holdFight）
        // 3~5 级（2026-11-27 实测 E5+B5 每分钟 :25~:40 就清完、干等 20~30s）：只囤一个野点（近的），整分打三波；
        // 6 级有鞋两个都囤（四波）。打的时候 hold 住吃螺旋
        if (aliveCnt == 2 && c.level < 3 && !hasTranq) {   // 1~2 级只拉一个（离得近的那个），3 级或有鞋两个都拉
            aliveCnt = 1;
            const float d0 = aiDist(c.x, c.y, A.campX[0], A.campY[0]), d1 = aiDist(c.x, c.y, A.campX[1], A.campY[1]);
            singleK = (d1 < d0) ? 1 : 0;
        }
        if (aliveCnt > 0) {
            a.pullMinute = minute;
            a.pullSingleK = (aliveCnt == 1) ? singleK : -1;
            a.pullBox[0] = a.pullBox[1] = -1;
            a.pullAggroOk[0] = a.pullAggroOk[1] = false;
            a.pullHitUsed[0] = a.pullHitUsed[1] = 0.0f;
            a.pullStep = (aliveCnt == 1 && singleK == 1) ? 2 : 1;
            a.pullTarget = 0;
            a.pullTargetHp = 0.0f;
            a.pullAt = now;
            a.pullStepAt = now;
            aiAxeLog(L"[技巧]", L"%.1fs 走去拉野（:50~:53 出手）：%ls（%ls）", sec, A.name,
                     aliveCnt == 2 ? L"双野一起拉" : L"单拉存活野点");
        }
    }
    if (a.pullStep >= 1) {
        // v40：拉野前仅在周围无近战怪（!meleeAny）时才捡鞋，避免 :48 贴脸捡鞋 0.3s 后挨打秒破 I0OI（v37_r2 连续破鞋 5 次！）
        if (a.tranqOnGround && !meleeAny && sec < 50.0f && sec >= 45.0f) {
            if (aiAxeTranqPickup(c, inv, now)) { a.nextOrder = now + 350; return; }
        }
        if (a.pullStep == 1 || a.pullStep == 2) {
            const int k = a.pullStep - 1;
            const bool isDouble = (a.pullSingleK < 0);
            const bool campAlive = aiAxeCampAlive(ci[k]) > 0;
            if (!campAlive) {
                a.pullStep = (a.pullStep == 1 && isDouble) ? 2 : 3;
                a.pullTarget = 0;
                a.pullStepAt = now;
                return;
            }
            const float cx = A.campX[k], cy = A.campY[k];
            // 出手时间（2026-11-27 用户：E5 不是 47.5 拉，而是 :50~:53 拉，拉着往 B5 走，顺便把 B5 也拉上）：
            // 双拉 E5 :51 出手、B5 :52.5 起（W 点灯 :52 起）；单拉 :52 出手。:47.5 只是开始走过去
            // 每个野点自己的出手秒数（失败一次往后推 1s：51 → 52 → 53；成功就固定；pull_timing.txt）。双拉第二个野点至少比第一个晚 1s
            aiAxePullTimingLoad();
            const int bk = aiAxeBoxIndexAt(cx, cy);
            float hitSec = (bk >= 0) ? g_aiPullHit[bk] : 51.0f;
            if (a.pullStep == 2 && isDouble && a.pullHitUsed[0] > 0.0f && hitSec < a.pullHitUsed[0] + 1.0f) hitSec = a.pullHitUsed[0] + 1.0f;
            if (hitSec > 54.0f) hitSec = 54.0f;
            const float timeoutSec = (std::min)(55.0f, hitSec + 2.0f);

            // 第二个野点用战斗饥渴（W，700 码）远程「点灯」拉仇恨，不用走到跟前（2026-11-27 用户：拉 E5 往 B5 走，
            // 学一个 2 技能给一个野怪点灯，再往区域外走，两个野点都拉出来，整分打四波）
            if (a.pullStep == 2 && isDouble && sec >= hitSec - 0.3f && nearestIn[k] && nearestIn[k]->dist < 680.0f
                && aiSkillUsable(c, 2, now)
                && aiCastSkillNow(c, 2, aiSkillKindFor(c.skills->skills[1]), nearestIn[k]->x, nearestIn[k]->y, nearestIn[k]->handle, now)) {
                aiAxeLog(L"[技巧]", L"%.1fs 战斗饥渴点灯野点 #%d（距 %.0f）→ 往盒外拉野点跑", sec, ci[k], nearestIn[k]->dist);
                a.pullBox[k] = bk; a.pullAggroOk[k] = true; a.pullHitUsed[k] = hitSec;
                a.pullStep = 3;
                a.pullTarget = 0;
                a.pullStepAt = now;
                a.nextOrder = now + 350;
                return;
            }
            if (sec < hitSec && sec >= 45.0f) {
                if (aiDist(c.x, c.y, cx, cy) > 320.0f) aiAxeMove(cx, cy);
                a.nextOrder = now + 250;
                return;
            }

            // 2026-11-28 用户：「拉野的时候要 A 一下，不然有些野怪光是靠近不起作用」→ 只认真打中（掉血）或打过之后野怪离开出生点追过来，
            // 不再把「走到 240 码内」当成拉到仇恨
            bool aggroed = false;
            if (nearestIn[k]) {
                if (a.pullTarget == nearestIn[k]->handle && nearestIn[k]->life < a.pullTargetHp - 1.0f) aggroed = true;
                if (a.pullTarget != 0 && aiDist(nearestIn[k]->x, nearestIn[k]->y, cx, cy) > 150.0f && nearestIn[k]->dist < 400.0f) aggroed = true;
            }
            if (aggroed || sec >= timeoutSec || sec < 45.0f) {
                a.pullBox[k] = bk; a.pullAggroOk[k] = aggroed; a.pullHitUsed[k] = hitSec;
                if (!aggroed) aiMarkSay(kAiMsgErr, L"[拉野] ❌ %ls :%.0f 出手没拉到仇恨", aiAxeBoxName(bk), hitSec);
                aiAxeLog(L"[技巧]", L"%.1fs 野点 #%d %ls → %ls", sec, ci[k],
                         aggroed ? L"已拉到仇恨" : L"超时转下一步",
                         (a.pullStep == 1 && isDouble) ? L"去拉第二个野点" : L"往盒外拉野点跑");
                a.pullStep = (a.pullStep == 1 && isDouble) ? 2 : 3;
                a.pullTarget = 0;
                a.pullStepAt = now;
                a.nextOrder = now + 150;
                return;
            }

            if (nearestIn[k]) {
                if (a.pullTarget != nearestIn[k]->handle) {
                    a.pullTarget = nearestIn[k]->handle;
                    a.pullTargetHp = nearestIn[k]->life;
                    a.pullStepAt = now;
                }
                aiAxeAttack(nearestIn[k]->handle, nearestIn[k]->x, nearestIn[k]->y);
            } else {
                // 看不见野怪：攻击移动（A 地）进野点，碰到第一只就打，不是只走过去
                if (aiSelectHero()) aiOrderTarget(0x000D000Fu, cx, cy, 0xFFFFFFFFu, 0xFFFFFFFFu);
            }
            a.nextOrder = now + 300;
            return;
        }

        if (sec >= 45.0f) {
            if (aiDist(c.x, c.y, A.pullX, A.pullY) > 140.0f || aiAxeBoxAt(c.x, c.y, 20.0f) != nullptr) {
                aiAxeMove(A.pullX, A.pullY);
            }
            a.nextOrder = now + 350;
            return;
        }
        int inBox = 0;
        for (const AiUnitState *u : c.neutrals) {
            if (u->dist < 1000.0f && aiAxeBoxAt(u->x, u->y, 0.0f)) ++inBox;
        }
        a.pullStep = 0;
        a.target = 0;
        a.pullEvalAt = now + 1500;   // 整分后 1.5s 看每个拉过的野点有没有刷出新的一波
        if (a.stackAway) {
            aiAxeLog(L"[技巧]", L"%.1fs %ls囤好一波（盒内新刷 %d 只），回%ls", sec, A.name, inBox, kAiAxeAreas[a.stackFromArea].name);
            a.stackAway = false;
            a.area = a.stackFromArea;
            a.phase = 1;
            a.phaseAt = now;
            a.nextOrder = now + 300;
            return;
        }
        aiAxeLog(L"[技巧]", L"%.1fs 整分刷新完成（英雄在 %.0f, %.0f，附近盒内怪 %d），就地开打", sec, c.x, c.y, inBox);
        // v34：仅当 450 码内真有野怪时才把完好静谧之鞋放脚边，避免在空拉野点白丢白捡！
        bool pullClose450 = false;
        for (const AiUnitState *u : c.neutrals) if (u->dist < 450.0f) { pullClose450 = true; break; }
        if (pullClose450 && !enemyHeroNear700 && !a.tranqOnGround && aiAxeTranqDrop(c, inv, sx, sy, now)) {
            a.holdFight = true; a.holdX = c.x; a.holdY = c.y; a.holdFightAt = now; a.holdFightOrderAt = 0; a.holdNoMeleeSince = 0;
            a.nextOrder = now + 400;
            return;
        }
        if (pullClose450) {
            a.holdFight = true; a.holdX = c.x; a.holdY = c.y; a.holdFightAt = now; a.holdFightOrderAt = 0; a.holdNoMeleeSince = 0;
        }
    }

    // （原「:44.5 后留着野点等 :47.5 囤野」已删：2026-11-28 用户「停留改为不停留，不断的找有野怪的地方，不要原地停留」）

    // 怪多时开吼减伤 + 强制挨打触发更多反击螺旋
    {
        int close = 0;
        for (const AiUnitState *u : c.neutrals) if (u->dist < 300.0f) ++close;
        if (close >= 3 && (c.lifeRatio < 0.85f || close >= 4) && c.mana >= 90.0f && aiSkillUsable(c, 1, now)
            && aiCastSkillNow(c, 1, aiSkillKindFor(c.skills->skills[0]), c.x, c.y, c.hero, now)) {
            aiAxeLog(L"[技巧]", L"身边 %d 只野怪、血 %.0f%%：开吼减伤+触发螺旋", close, c.lifeRatio * 100.0f);
            a.nextOrder = now + 500;
            return;
        }
    }

    // v23（用户提示）：大野怪（maxLife >= 750）血量低于大招斩杀线（6.83d 1 级大招 250）时直接开淘汰之刃（R）秒杀 + 触发 6 秒 +40% 移速攻速！
    if (c.level >= 6 && c.mana >= 60.0f && a.pullStep == 0 && a.dualStep == 0 && aiSkillUsable(c, 4, now)) {
        const float cullThresh = (c.level >= 11) ? 320.0f : 245.0f;
        const AiUnitState *cullTarget = nullptr;
        for (const AiUnitState *u : c.neutrals) {
            if (u->dist < 280.0f && u->maxLife >= 750.0f && u->life > 1.0f && u->life <= cullThresh) {
                if (!cullTarget || u->life > cullTarget->life) cullTarget = u;
            }
        }
        if (cullTarget && aiCastSkillNow(c, 4, aiSkillKindFor(c.skills->skills[3]), cullTarget->x, cullTarget->y, cullTarget->handle, now)) {
            aiAxeLog(L"[技巧]", L"大招斩杀大野（剩余 %.0f/%.0f 血），触发 6s +40%% 移速攻速加速！", cullTarget->life, cullTarget->maxLife);
            a.nextOrder = now + 450;
            return;
        }
    }

    // 区里没有看得见的野怪：在站位等刷新（:46~:60 绝不往野点盒里走，修复封野！）
    if (!nearest) {
        if (sec < 46.0f) {
            for (int k = 0; k < 2; ++k) {
                const int campLeft = aiAxeCampAlive(ci[k]);   // 看不见时沿用记忆（囤的野拉出去后可能在视野外）
                if (campLeft <= 0) continue;
                const AiCamp &cp = g_aiCamps[ci[k]];
                const float d = aiDist(c.x, c.y, cp.x, cp.y);
                if (d > 350.0f) {
                    if (aiAxeTranqPickup(c, inv, now)) { a.nextOrder = now + 400; return; }
                    aiAxeMove(c.x + (cp.x - c.x) * (d - 300.0f) / d, c.y + (cp.y - c.y) * (d - 300.0f) / d);
                    if (now >= a.nextLog) { a.nextLog = now + 20000; aiAxeLog(L"[打野]", L"野点 #%d 活着（%d 只）但看不见，走过去", ci[k], campLeft); }
                    a.nextOrder = now + 1000;
                    return;
                }
            }
        }
        aiAxeTranqPickup(c, inv, now);
        if (!a.tranqOnGround && aiDist(c.x, c.y, sx, sy) > 120.0f) aiAxeMove(sx, sy);
        if (now >= a.nextLog) { a.nextLog = now + 30000; aiAxeLog(L"[打野]", L"%ls没有野怪，在站位 (%.0f, %.0f) 等刷新", A.name, sx, sy); }
        a.nextOrder = now + 1000;
        return;
    }

    // :56.5 以后不待在任何封野盒里（防止封野）
    if (sec >= 56.5f && aiAxeBoxAt(c.x, c.y, 10.0f)) {
        aiAxeMove(sx, sy);
        aiAxeLog(L"[技巧]", L"%.1fs 还在封野盒里 → 回站位，不封野", sec);
        a.nextOrder = now + 900;
        return;
    }

    // ---- 双野同拉同打（用户提示 #5）：砍开树后 E5+B5 / P25 两野点都活着且 < :43 时，拉 A 穿树缝拉 B 到中间一起打！----
    if (a.dualStep == 0 && a.pullStep == 0 && !a.holdFight && (a.area == 0 || a.area == 1) && a.areaTreesCut[a.area]
        && sec < (((minute % 2) == 1) ? 38.0f : 43.0f) && a.dualDoneMinute != minute && c.lifeRatio >= (hasTranq ? 0.42f : 0.50f)
        // 2026-11-27 统计（录像 20261127-230041）双野 10 次成 5 次：失败 3 次是刚从符点回来（离站位 ~1500）就开拉，9s 超时没走到第二个野点；
        // 1 次 7:40 开拉被 :51 看符打断 → 离站位 700 内才开拉；奇数分 :38 后不开拉
        && aiDist(c.x, c.y, sx, sy) < 700.0f
        // P25：以前追着打 W5 大野血掉到 4%；2026-11-27 用户：砍开标记树后 P25 也能双野，拉过来 hold 住用 E → 5 级、血 70% 起再开
        && ((a.area == 0 && (c.level >= 2 || hasTranq)) || (a.area == 1 && c.level >= 5 && c.lifeRatio >= 0.70f))
        && aiAxeCampAlive(ci[0]) > 0 && aiAxeCampAlive(ci[1]) > 0) {
        // 开拉前先砍掉身边 600 码内长回来的关键树（两个野点之间的树长回来，拉着怪就得绕路，2026-11-27 用户：「你非要绕过去再砍」）
        if (aiHasItemTag(inv, AI_ITEM_QUELLING) >= 0 && aiAxeCutNearMarkedTree(c.x, c.y)) {
            a.cutting = true;
            a.nextOrder = now + 300;
            return;
        }
        // v36：去掉开拉前丢鞋（v35 在距野 >620 码时触发 31s 丢捡死循环！），统一在 dualStep==1 靠近野点 <450 码时丢鞋，既享 +90 移速又零碎鞋零死循环！
        a.dualDoneMinute = minute;
        a.dualStep = 1;
        a.dualStepAt = now;
        // 顺序：离汇合点（站位）远的野点先拉，回程路过近的野点再拉一下，两波一起跟到站位
        //   E5+B5：E5 远（~1160）先拉，B5 就在站位旁；P25：W5 远（~770，穿标记树缺口）先拉，F5（~460）后拉
        a.dualFirst = (aiDist(sx, sy, A.campX[1], A.campY[1]) > aiDist(sx, sy, A.campX[0], A.campY[0])) ? 1 : 0;
        aiAxeLog(L"[技巧]", L"双野同打开始：%ls（先拉 #%d 再拉 #%d，带到中心汇合吃反击螺旋）", A.name,
                 ci[a.dualFirst], ci[1 - a.dualFirst]);
    }
    if (a.dualStep >= 1) {
        // 血线跌破 25% 或快到 :46 拉野时间则提前结束汇合
        if (c.lifeRatio < 0.25f || sec >= 46.0f || now - a.dualStepAt > 9000) {
            a.dualStep = 0;
        } else if (a.dualStep == 1) {
            // 先贴近 190 码打中远的野点触发仇恨；若仍穿着完好静谧之鞋则在 450 码外先丢脚边防碎鞋！
            const int f = a.dualFirst;
            if (!enemyHeroNear700 && !a.tranqOnGround && nearestIn[f] && nearestIn[f]->dist < 450.0f
                && aiAxeTranqDrop(c, inv, c.x, c.y, now)) {
                a.nextOrder = now + 400;
                return;
            }
            if (nearestIn[f] && nearestIn[f]->dist < 190.0f) {
                aiAxeAttack(nearestIn[f]->handle, nearestIn[f]->x, nearestIn[f]->y);
                a.dualStep = 2;
                a.dualStepAt = now;
                a.nextOrder = now + 450;
                return;
            }
            aiAxeMove(A.campX[f], A.campY[f]);
            a.nextOrder = now + 350;
            return;
        } else if (a.dualStep == 2) {
            // v34：穿树缝跑向另一个野点，打一下拉到仇恨后在两野点真中心 (3000, -4550) 汇合（距 E5 840、距 B5 520，两波都不脱战！）
            const int g = 1 - a.dualFirst;
            if (nearestIn[g] && nearestIn[g]->dist < 280.0f) {
                aiAxeAttack(nearestIn[g]->handle, nearestIn[g]->x, nearestIn[g]->y);
                a.dualStep = 0;
                a.target = 0;
                const float hx = (a.area == 0) ? 3000.0f : sx;
                const float hy = (a.area == 0) ? -4550.0f : sy;
                a.holdFight = true; a.holdX = hx; a.holdY = hy; a.holdFightAt = now; a.holdFightOrderAt = 0; a.holdNoMeleeSince = 0;
                ++a.doublePullCount;
                aiAxeLog(L"[技巧]", L"双野已拉到（#%d + #%d），带回中心 (%.0f, %.0f) 开吼吃螺旋", ci[a.dualFirst], ci[g], hx, hy);
                a.nextOrder = now + 500;
                return;
            }
            aiAxeMove(A.campX[g], A.campY[g]);
            a.nextOrder = now + 350;
            return;
        }
    }

    // ---- I5 卡视野（Gemini dota-683d-sentinel-camp-los-points.md）：打到 I5 的怪后退到西边树后 (976, -4464) hold，
    // 黑暗巨魔（500 射程）看不到斧王就得绕树走过来近身，吃反击螺旋、少挨远程。每分钟一次，血 >= 45% ----
    if (a.area == 2 && !a.holdFight && a.pullStep == 0 && a.dualStep == 0 && a.losHoldMinute != minute
        && c.lifeRatio >= 0.45f && now - a.lastNeutralHurtAt < 1500 && sec < 50.0f) {
        bool close = false;
        for (const AiUnitState *u : c.neutrals) if (u->dist < 350.0f) { close = true; break; }
        if (close) {
            a.losHoldMinute = minute;
            a.holdFight = true; a.holdX = 976.0f; a.holdY = -4464.0f; a.holdFightAt = now; a.holdFightOrderAt = 0; a.holdNoMeleeSince = 0;
            aiAxeLog(L"[技巧]", L"%.0fs I5 打到了：退到树后卡视野点 (976, -4464) hold，逼远程绕树近身", sec);
        }
    }

    // ---- hold 住打（v34：仅当近身 >= 2 只野怪时 hold 吃螺旋；否则直接普攻最近怪，彻底消除 v33 五次 4~8s 原地发呆！）----
    if (a.holdFight) {
        bool any700 = false;
        int meleeCount = 0;
        for (const AiUnitState *u : c.neutrals) {
            if (u->dist < 700.0f) any700 = true;
            if (u->dist < 185.0f) ++meleeCount;
        }
        const bool melee = (meleeCount > 0);
        if (melee) a.holdNoMeleeSince = 0;
        else if (a.holdNoMeleeSince == 0) a.holdNoMeleeSince = now;
        const bool walking = aiDist(c.x, c.y, a.holdX, a.holdY) > 150.0f && now - a.holdFightAt < 5000;
        const bool noProgress = !walking && now - a.holdFightAt > 3500 && now - a.lastNeutralHurtAt > 2000;
        if (!any700 || now - a.holdFightAt > 25000 || noProgress
            || (!walking && now - a.holdFightAt > 5000 && a.holdNoMeleeSince && now - a.holdNoMeleeSince > 2000)) {
            aiAxeLog(L"[技巧]", L"hold 结束（%ls，%.0fs），转普通攻击",
                     !any700 ? L"附近没野怪" : (noProgress ? L"3s 没打掉野怪血" : L"只剩够不着的"), (float)(now - a.holdFightAt) / 1000.0f);
            a.holdFight = false;
        } else if (walking && meleeCount < 2) {
            aiAxeMove(a.holdX, a.holdY);
            a.nextOrder = now + 300;
            return;
        } else if (meleeCount >= 2) {
            if (now - a.holdFightOrderAt >= 2000) {
                if (aiSelectHero()) aiOrderImmediate(0x000D0019u);
                a.holdFightOrderAt = now;
            }
            a.nextOrder = now + 300;
            return;
        } else if (best || nearest) {
            // 近身不足 2 只时不干站着 hold，立刻普攻最近野怪零发呆！
            const AiUnitState *ht = best ? best : nearest;
            aiAxeAttack(ht->handle, ht->x, ht->y);
            a.nextOrder = now + 350;
            return;
        }
    }

    // 开打：700 码内无敌方英雄且 430 码内有野怪时先放完好静谧之鞋，避免被远程/近战野怪打碎！
    if (!enemyHeroNear700 && nearest->dist < 430.0f && aiAxeTranqDrop(c, inv, sx, sy, now)) {
        a.nextOrder = now + 400;
        return;
    }
    const AiUnitState *t = best ? best : nearest;
    if (t->handle != a.target || now >= a.stepAt) {
        a.target = t->handle;
        a.stepAt = now + 2500;
        aiAxeAttack(t->handle, t->x, t->y);
    }
    a.nextOrder = now + 300;
}

// ===========================================================================
// 打野录制（-rec jungle / -rec stop）：2026-11-25 用户「让我亲自示范一次高效打野，你做好记录」
// 写到 hook.dll 同目录 records\jungle\<英雄>\<时间>.csv，每 5s 落盘一次（游戏崩了也不丢多少）：
//   trace：每 250ms 英雄位置 / 血 / 蓝 / 等级 / 金币 + 1400 内野怪（野点 / 类型 / 血 / 坐标）
//   order：玩家的原始指令（移动 / 攻击 / 右键 / 停 / 保持，物品使用，含目标）
//   inv / level / camp：物品栏变化、升级、野点存活数变化
// 这些数据用来照着改 -task axe（站位、出手时机、拉双野、卡视野、看符路线）。
// ===========================================================================
struct AiJungleRec {
    bool active = false;
    std::wstring path;
    std::string buf;
    ULONGLONG start = 0, nextTrace = 0, nextFlush = 0;
    uint32_t types[6] = {};
    int level = -1;
    std::vector<int> campAlive;
    int orders = 0, traces = 0;
};
static AiJungleRec g_aiJRec;
static std::mutex g_aiJRecMutex;
static std::atomic<int> g_aiJRecReq{ -1 };   // 聊天线程写：1 开始 / 0 停止

static void aiJRecFlushLocked()
{
    AiJungleRec &r = g_aiJRec;
    if (r.path.empty() || r.buf.empty()) return;
    FILE *f = nullptr;
    if (_wfopen_s(&f, r.path.c_str(), L"a") == 0 && f) {
        fwrite(r.buf.data(), 1, r.buf.size(), f);
        fclose(f);
    }
    r.buf.clear();
}

// 玩家原始指令（war3hook_ai_score.inl 的 aiRecordPlayerOrder 转过来，网络线程调用）
static void aiJungleRecOrder(uint8_t actionType, uint32_t orderId, float x, float y, uint32_t targetObj1)
{
    std::lock_guard<std::mutex> lock(g_aiJRecMutex);
    AiJungleRec &r = g_aiJRec;
    if (!r.active || r.buf.size() > 8u * 1024 * 1024) return;
    const ULONGLONG now = GetTickCount64();
    char b[160];
    sprintf_s(b, "order,%.3f,%.1f,%02X,%08X,%.0f,%.0f,%08X\n", (float)(now - r.start) / 1000.0f, aiGameClock(now),
              (unsigned)actionType, orderId, x, y, targetObj1);
    r.buf.append(b);
    ++r.orders;
}

static void aiJungleRecStart(ULONGLONG now)
{
    AiHeroCtx c;
    if (!aiBuildCtx(c)) { aiMarkSay(kAiMsgErr, L"[录制] 英雄不可用，没开始录制"); return; }
    std::lock_guard<std::mutex> lock(g_aiJRecMutex);
    AiJungleRec &r = g_aiJRec;
    aiJRecFlushLocked();
    r = AiJungleRec{};
    const std::string hero = codeToString(c.heroType);
    std::wstring d = aiMarkSiblingPath(L"records\\");
    CreateDirectoryW(d.c_str(), nullptr);
    d += L"jungle\\"; CreateDirectoryW(d.c_str(), nullptr);
    d += std::wstring(hero.begin(), hero.end()) + L"\\"; CreateDirectoryW(d.c_str(), nullptr);
    SYSTEMTIME t; GetLocalTime(&t);
    wchar_t name[64];
    swprintf_s(name, L"%04d%02d%02d-%02d%02d%02d.csv", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    r.path = d + name;
    FILE *f = nullptr;
    if (_wfopen_s(&f, r.path.c_str(), L"w") != 0 || !f) { aiMarkSay(kAiMsgErr, L"[录制] 建不了文件 %ls", r.path.c_str()); r.path.clear(); return; }
    fputs("\xEF\xBB\xBF", f);
    fprintf(f, "# jungle demo by human | hero=%s team=%u | start clock=%.1f\n", hero.c_str(), (unsigned)resolveLocalPlayerTeam(), aiGameClock(now));
    fputs("# trace,t,clock,heroX,heroY,lifeRatio,mana,level,gold,neutrals(camp:type:life:maxLife:x:y;...)\n", f);
    fputs("# order,t,clock,actionType(10 无目标/11 点/12 单位/13 物品),orderId,x,y,targetObj\n", f);
    fputs("# inv,t,clock,slot1..slot6 types | level,t,clock,level | camp,t,clock,idx,alive,sumMaxLife,x,y\n", f);
    aiLoadPosMarks();
    for (size_t i = 0; i < g_aiPosMarks.size(); ++i)
        fprintf(f, "# mark P%zu %.0f %.0f arc=%.0f..%.0f\n", i + 1, g_aiPosMarks[i].x, g_aiPosMarks[i].y, g_aiPosMarks[i].arcFrom, g_aiPosMarks[i].arcTo);
    fclose(f);
    r.active = true;
    r.start = now;
    aiMarkSay(kAiMsgOk, L"[录制] 开始录制打野示范：%ls（-rec stop 结束；每 5 秒自动保存）", r.path.c_str());
}

static void aiJungleRecStop(const wchar_t *why)
{
    std::lock_guard<std::mutex> lock(g_aiJRecMutex);
    AiJungleRec &r = g_aiJRec;
    if (!r.active) return;
    aiJRecFlushLocked();
    r.active = false;
    aiMarkSay(kAiMsgOk, L"[录制] 结束（%ls）：指令 %d 条、轨迹 %d 条 → %ls", why, r.orders, r.traces, r.path.c_str());
}

static void aiTickJungleRec(ULONGLONG now)
{
    const int req = g_aiJRecReq.exchange(-1);
    if (req == 1) aiJungleRecStart(now);
    else if (req == 0) aiJungleRecStop(L"-rec stop");
    if (!g_aiJRec.active || now < g_aiJRec.nextTrace) return;
    AiHeroCtx c;
    if (!aiBuildCtx(c, 1400.0f)) return;
    const AiInventory inv = aiReadInventory(c.hero);
    const float clock = aiGameClock(now);
    std::lock_guard<std::mutex> lock(g_aiJRecMutex);
    AiJungleRec &r = g_aiJRec;
    r.nextTrace = now + 250;
    const float t = (float)(now - r.start) / 1000.0f;
    char b[200];
    sprintf_s(b, "trace,%.2f,%.1f,%.0f,%.0f,%.3f,%.0f,%d,%u,", t, clock, c.x, c.y, c.lifeRatio, c.mana, c.level, aiLocalGold());
    r.buf.append(b);
    for (const AiUnitState *u : c.neutrals) {
        auto it = g_aiNeutralCamp.find(u->handle);
        sprintf_s(b, "%d:%s:%.0f:%.0f:%.0f:%.0f;", it == g_aiNeutralCamp.end() ? -1 : it->second, codeToString(u->typeId).c_str(),
                  u->life, u->maxLife, u->x, u->y);
        r.buf.append(b);
    }
    r.buf.push_back('\n');
    ++r.traces;
    if (inv.valid && memcmp(inv.types, r.types, sizeof(r.types)) != 0) {
        memcpy(r.types, inv.types, sizeof(r.types));
        sprintf_s(b, "inv,%.2f,%.1f", t, clock);
        r.buf.append(b);
        for (int i = 0; i < 6; ++i) { r.buf.push_back(','); r.buf.append(inv.types[i] ? codeToString(inv.types[i]) : std::string("-")); }
        r.buf.push_back('\n');
    }
    if (c.level != r.level) {
        r.level = c.level;
        sprintf_s(b, "level,%.2f,%.1f,%d\n", t, clock, c.level);
        r.buf.append(b);
    }
    if (r.campAlive.size() != g_aiCamps.size()) r.campAlive.assign(g_aiCamps.size(), -1);
    for (size_t i = 0; i < g_aiCamps.size(); ++i) {
        if (g_aiCamps[i].alive == r.campAlive[i]) continue;
        r.campAlive[i] = g_aiCamps[i].alive;
        sprintf_s(b, "camp,%.2f,%.1f,%zu,%d,%.0f,%.0f,%.0f\n", t, clock, i, g_aiCamps[i].alive, g_aiCamps[i].sumMaxLife,
                  g_aiCamps[i].x, g_aiCamps[i].y);
        r.buf.append(b);
    }
    if (now >= r.nextFlush) { r.nextFlush = now + 5000; aiJRecFlushLocked(); }
}

// 其余玩家动作（物品使用 / 丢物品 / 放技能…，war3hook_lobby.cpp 调用）：只录，不算接管
void aiRecordPlayerOrderRaw(uint8_t actionType, uint32_t orderId, float x, float y, uint32_t targetObj1)
{
    aiJungleRecOrder(actionType, orderId, x, y, targetObj1);
}
