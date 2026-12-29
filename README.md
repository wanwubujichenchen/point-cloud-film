# 暗场点线叙事 · point-cloud-film

**[在哔哩哔哩观看样片《DeepSeek，帮我拯救世界》](https://www.bilibili.com/video/BV1WB2pzBEeR/)**

样片含快速闪光与强冲击声，建议先调低音量。

这份 Agent Skill 适合用点云、结构线和体积光制作科幻短片。它把分镜、空间关系、声音和逐帧返修串在一起，附带两个核对工具和一个可以独立渲染的短例。

![《回灯》四帧。沿栈桥向前，灯室亮起，光束扫过海面，远船回灯。](assets/beacon.png)

*独立示例《回灯》，12 秒。远船的位置保持不变，观众能否从一扇窗和水面的变化看出船在回应灯塔？* [查看分镜与返修过程](references/example.md)

## 在自己的项目中使用

从项目根目录运行以下命令，或者下载本仓库 ZIP，将包含 `SKILL.md` 的文件夹放在 `.agents/skills/point-cloud-film/`。

```sh
git clone https://github.com/wanwubujichenchen/point-cloud-film.git .agents/skills/point-cloud-film
```

在支持项目技能的 Codex 会话中，可以直接试一段具体的委托。

> 用 $point-cloud-film 做一段 12 秒的夜港试镜。暴雨过后，断电的码头上只有一盏信号灯。让观众看懂远处有人回应，不能用对白或字幕。先列出每个镜头的起止帧，再做亮灯与不亮灯的对照。

只想了解方法时，从 [SKILL.md](SKILL.md) 开始。可沿用自己的制作软件和素材。

| 任务 | 入口 |
| --- | --- |
| 确定每个镜头发生什么，安排声音与留白 | [分镜与声音](references/story-sound.md) · [镜头工作单](assets/shot-card.md) |
| 处理遮挡、尺度、运镜与暗部层次 | [画面与摄影](references/visual.md) |
| 接手旧版本，拆解审片意见 | [接手与返修](references/review.md) |
| 统一帧率、定位批注与查找断帧 | [核对工具](references/tools.md) |
| 抽检画面、声音和交付文件 | [印片与交付](references/delivery.md) |

## 跑一次核对

进入技能目录，用 Python 3.9 或更新版本运行以下命令。核对分段计划只需 Python 标准库。

```sh
python -B scripts/cut_check.py assets/cut.json --bounds
```

示例计划有三段，共 288 帧，帧率为 24 fps。检查自己的成片时还需 FFprobe，完整解码还需 FFmpeg。[独立渲染《回灯》](references/example.md)另需支持 OpenMP 的 g++ 和带 libx264 的 FFmpeg。

## 使用许可

**仅限非商业用途。** 可免费使用、修改、分享。商业使用需另获授权，详见 [非商业使用许可](LICENSE)。本许可只适用于仓库内提供的内容，外链样片、第三方软件和素材的权利各自独立。
