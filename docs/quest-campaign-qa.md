# Quest 3 主线实测清单

**全流程佩戴验收待测，含主线剧透。** 下表是验收目标。代码只能确认映射和默认值，攻略只用于核对原作动作。新档沿 B 组推进，解锁对应动作就先验 A 组。中后期存档可用于复现，单点通过不能替代整条路线。佩好腕带，留出挥动空间，出现眩晕或追踪异常就停下。

## 已验证范围

- Quest 3 用存档副本回放了开场实时过场。观察到远景、移动近景与回落连续使用原作第三人称镜头，最后交还第一人称。将同一开场的 7 组镜头轨迹重新送入视角逻辑，都没有在移动近景中途退出第三人称。这里只检查了镜头状态和渲染日志，仍要戴机核对人物构图、字幕和舒适度。
- 自动测试覆盖准星消失后切剑、弹弓与普通道具交接、暂停、甲虫、锁孔、潜水、翻滚、手柄失追、暗角和摇杆回中。它们只验证给定输入下的运行时行为。每章的实际操作和通关结果仍需在游戏内验证。

## 开测前

- 记下构建版本、游戏版本、存档槽和实际设置。按[安卓默认值](../runtime/vr/vr_settings.h)，第一人称按头朝向移动，右摇杆横拨转 30°，第三人称运镜暗角强度 1.0，手持剑碰撞开启，独立挥砍的剑尖速度阈值为 3 m/s。已有配置优先。不要为过关先调低画质或加大挥幅。
- [Touch 映射](../runtime/vr/vr_input.c)中，左扳机是 ZL 锁定，右扳机是 ZR，两侧握把分别是 L、R。右手 A 互动，B 返回或长按冲刺。左手 X 打开地图，Y 打开装备。**游戏提示 X 时按右摇杆**。右摇杆上、下对应方向键上、下，每次换方向先回中。
- **组合键**　先按住左摇杆，0.6 秒内按下右摇杆发送游戏 Y，或横拨右摇杆发送方向键左、右。两边都松开、回中后再做下一次。单独长按左摇杆仍打开设置。测试时确认没有连带转身、开设置或发出 X。
- **临时第三人称**　第一人称游戏中先按住左摇杆，0.6 秒内下拨右摇杆。松开、回中，再做一次恢复自动切换。原作正接管镜头时会等该段结束。单独下拨右摇杆仍可唤鸟。过场结束后，左摇杆先回中再移动，检查方向是否跟随头显。
- **战斗手感**　参考 [Behemoth 的格挡和反击](https://blog.playstation.com/2024/05/30/skydances-behemoth-gameplay-revealed-launches-on-ps-vr2-fall-2024/)
  和 [Until You Fall 的方向要求](https://schellgames.com/games/until-you-fall)，分别观察剑路、接触、敌人反应。对同一敌人交替试空挥、打在防御上、打中破绽。盾反与伤害以原作反馈为准，未引入新的盾牌物理碰撞或命中震动。

## A 组　先验战斗和基本操作

参考[任天堂体感演示](https://zelda.nintendo.com/skyward-sword-hd/gameplay/)、[HD 体感操作表](https://outsidergaming.com/the-legend-of-zelda-skyward-sword-hd-complete-controls-guide-for-nintendo-switch-motion-button-controls/)和[训练场与乘鸟仪式](https://www.linkshideaway.com/skyward-sword-hd-walkthrough/wing-ceremony/)。每种基础剑盾动作做 5 次，分开记录识别、命中和误触次数。偶尔成功要记录漏判条件。

| 编号 | 操作 | 通过条件 |
|---|---|---|
| A0 实时过场 | 新开场观察拉远、近景和回落。再试短对话、转场、跳过、待机唤醒、按住前进看过场和临时第三人称 | 移动近景不中途闪回第一人称，双眼字幕可读。运镜暗角跟随原作镜头，转头不触发。回到游戏无强制转头、误挥或自动前进。单独记录未识别的近景 |
| A1 训练场 | 拔剑，按木桩切口练横、竖、斜劈和直刺。再慢速换边、收剑、拔剑 | 从两个方向切中对应木桩，刺击未变成劈砍。回手、走动、转头不额外出招 |
| A2 盾与锁定 | 装好盾，按住左扳机，左手向前短推举盾，来袭时再推盾击，侧移后右手还击 | 判断敌人是否被打断及自身是否受伤。仅看见盾随手动不能判通过。抬盾近脸后恢复追踪不误挥剑 |
| A3 蓄力 | 取得女神剑后右手朝上稳住，蓄满后横挥或竖挥激活目标。再做高位斜劈、举起道具 | 蓄力有可见反馈，释放方向与手势一致。普通高位动作不吸附成竖直姿态 |
| A4 组合技 | 双手同向横挥及竖挥练回旋斩。击倒敌人后锁定，按提示双手上抬再下击，接着练盾击转直刺 | 分别出现回旋、终结和反击。体力足够时，连续出招不吞第二招，单次挥动不重复结算 |
| A5 身体与视野 | 面对固定地标，保持头朝向，冲刺中摆左手翻滚，再测锁定侧移、攀爬和开门。低头看手臂 | 角色移动时，第一人称视线不随动画翻滚或强转。双臂与手中装备连续可见，胸腹和脚不挡眼 |
| A6 飞行 | 离台后右摇杆下拨唤鸟。右手倾斜转向、上挥振翅，按右摇杆冲刺、B 减速、A 抓取，离鸟后用 ZR 开伞 | 完成仪式并落地。自动切第三人称时上下方向仍有效，摇杆横拨不触发 VR 转向，回到第一人称无突转 |
| A7 菜单与门 | 瞄准中切地图、装备，B 返回。长按左摇杆 0.6 秒开 VR 设置，左右扳机轮流点选。门边分别试 A、空握、抓牢后旋腕再拉门 | 游戏菜单可指到四角。设置中不误射，退出后松开再按生效。仅抓住把手的一侧占用握把，另一侧仍有响应。默认抓取范围 40 cm，旋转 60°。分别试左右手抓门和松手后切换道具 |
| A8 续玩 | 在鸟雕像另槽保存，记下地点和装备。按住扳机或摇杆进入待机，唤醒后松手。正常退出应用并冷启动，读同一槽 | 唤醒不补发攻击、转向或设置点击。冷启动后进度与装备正确，双眼、头追、锁定、剑盾和菜单均可再用 |

## B 组　沿主线查阻断点

每行完成后还要进入下一段并恢复操作。每座迷宫遇到首领门都要用 A 检查，旋转钥匙，B 退出，再进入并开门。记录特写能否看全、退出是否还原头追。路线见 [HD 分章攻略](https://www.linkshideaway.com/skyward-sword-hd-walkthrough/)，战斗判定可查[各阶段首领攻略](https://www.imore.com/skyward-sword-hd-bosses-how-beat-all-bosses)。

| 章节 | 实测动作与过关信号 |
|---|---|
| B1 [森林](https://www.linkshideaway.com/skyward-sword-hd-walkthrough/faron-woods/) → [天望神殿](https://www.linkshideaway.com/skyward-sword-hd-walkthrough/skyview-temple/) | 上拨搜索，走绳、荡绳、弹弓打靶。慢转剑尖让眼门追踪，甲虫穿洞触发机关后回收。诱导吉拉希姆防守再换向破防 |
| B2 [大地神殿](https://www.linkshideaway.com/skyward-sword-hd-walkthrough/earth-temple/) | 低手把炸弹滚进窄洞，站上石球转向过岩浆。首领吸气时投弹，切回剑攻击露出的眼睛 |
| B3 [沙漠](https://www.linkshideaway.com/skyward-sword-hd-walkthrough/lanayru-desert/) → [采矿场](https://www.linkshideaway.com/skyward-sword-hd-walkthrough/lanayru-mining-facility/) | 飞甲虫搬炸弹，激活时空石，控制吹风壶吹沙和机关。按钳口方向斩击，吹出潜沙首领后直刺眼睛 |
| B4 [封印之地与竖琴](https://www.linkshideaway.com/skyward-sword-hd-walkthrough/the-imprisoned/) | 追击被封印者，击倒后按方向打入封印柱。按右摇杆取琴，按住 A 随节拍左右摆动右手拨弦。每次试炼都查入口搜索、装备禁用、收集及返回后武器恢复 |
| B5 [水龙鳞片与湖区](https://www.zeldadungeon.net/skyward-sword-walkthrough/lake-floria/) → [古代大石窟](https://www.linkshideaway.com/skyward-sword-hd-walkthrough/ancient-cistern/) | **先单测水面和下潜**。浮游时轻低头，随后潜过水下通道、补气、旋冲跃出。用鞭拉开关、荡过缺口，拆首领手臂后拾大剑破防 |
| B6 [沙海](https://www.linkshideaway.com/skyward-sword-hd-walkthrough/lanayru-sand-sea/) → [沙上船](https://www.zeldadungeon.net/skyward-sword-walkthrough/sandship/) | 连续钩爪转移、矿车过弯、驾船瞄准。右手瞄准，按住左扳机并将左手后拉，松开左扳机射时空石。蓄力斩触手，切弓射眼再近战。试射击后立刻切剑和终结，检查准星是否继续控制右手 |
| B7 [火山](https://www.linkshideaway.com/skyward-sword-hd-walkthrough/volcano-summit/) → [古之大祭殿](https://www.zeldadungeon.net/skyward-sword-walkthrough/fire-sanctuary/) | 护送运水，剑尖刺起水球并挥剑投进蛙口，地下挖掘和推炸弹。出土后恢复正常视角，再战吉拉希姆时能避开防守方向连续变招 |
| B8 [时光之门与空战](https://www.linkshideaway.com/skyward-sword-hd-walkthrough/gate-of-time/) → [勇者之诗](https://www.zeldadungeon.net/skyward-sword-walkthrough/song-of-the-hero/) | 再战及三战检查投石器瞄准、空中落点与封印。乘鸟螺旋冲撞后落背反弹攻击。验证水下收音符、失去装备后逐件取回、跟随时空石矿车及最后试炼 |
| B9 [天空塔](https://www.linkshideaway.com/skyward-sword-hd-walkthrough/sky-keep/) → [最终战](https://www.zeldadungeon.net/skyward-sword-walkthrough/final-showdown/) | 调换房间并走通三条路线。群战切换锁定。吉拉希姆终战击落追击、破剑、刺胸。终焉者二阶段举剑引雷、释放、追击，在有效窗口终结，验证结局与后续存档提示 |

## 如何判定和复现

- **潜水需要实测。** [视点逻辑](../runtime/vr/vr_rig.c)确认浮游后，用眼点与脚的高度差识别下潜，自动切到第三人称，出水后恢复。分别测试慢潜、快速潜入和水下直接读档。没有经过水面的情况可能无法自动切换。若氧气下降但视点留在水上，用临时第三人称继续，记录为自动切换失败。
- **镜头与帧率分开判。** 飞鸟、甲虫、锁孔特写和过场检查双眼有无裁切。第三人称运镜时暗角渐入，停稳或回第一人称后消退。单独转头不应触发。训练场、飞行、群战各采 60 秒，记录实际分辨率、应用帧率、CPU/GPU 帧时间和掉帧。72 Hz 每帧约 13.9 ms，仅有头显刷新率不能判定稳 72 帧。[Quest 性能与画质说明](BUILD-quest.md#first-person-and-camera-comfort)
- **卡住时一次只改一个条件。** 先松开双手按键、摇杆回中再试。准星异常先退出瞄准再进。门把无响应改试 A。对比失败前后视角、控制器是否失追、是否刚退出暂停或待机。发生不适、无法推进或存档异常，停止该项并保留原档。
- 每项填写 `编号｜构建与槽位｜场景｜动作顺序｜成功/尝试｜误触｜实际结果｜待测/通过/阻断/仅绕过｜本地日志时间`。只记录必要的诊断信息，存档、游戏资源和生成代码留在本地。
