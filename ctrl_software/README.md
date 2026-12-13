# 课堂积分 · PC 配套软件

Windows 桌面程序，Java 17，**零第三方依赖**（不用 Maven/Gradle，不需要联网下载 jar）。

## 编译 / 运行

```bat
build.bat      :: 编译，产物 build\ctrl_software.jar
run.bat        :: 编译（如果还没编译）+ 启动
```

需要 JDK 17（`javac` 在 PATH 里即可，本机：`C:\Program Files\Microsoft\jdk-17.0.14.7-hotspot`）。

## 功能

| 功能 | 说明 |
|---|---|
| 连接 Pico | 自动列出 COM 口（读注册表），点「连接」完成握手并给设备校时 |
| 新建班级 | Flash 里最多 8 个班级槽位，选空槽位建班 |
| 设为当前班 | Pico 开机显示这个班 |
| 编辑名单 | 文本方式批量编辑（每行 `学号 姓名`），最多 50 人 |
| 刻录名单到 Pico | 擦除该班学生区 → 分块写入 → 写人数 |
| 修改积分 | 选中学生输入新总分，生成一条**修正记录**放入待保存队列 |
| 保存到 Pico | 把待保存队列追加写入 Flash 流水账（可回溯） |
| 导出 xlsx / csv | xlsx 含「积分汇总」+「流水账」两张表；csv 为汇总表（带 BOM，Excel 不乱码） |
| 清空流水账 | 清空当前班记录（总分归零，二次确认） |

## 数据流

```
Pico（键盘加分） ──► Flash 流水账 ──► PC 读出来汇总/导出
PC 改分 ──► 待保存队列 ──► 「保存到 Pico」追加修正记录 ──► Flash
```

总分永远由流水账累加得出，任何一次加减都能追溯到时间、原因和来源（键盘 / PC 修正）。

## 目录

```
ctrl_software/
  build.bat / run.bat
  src/main/java/com/pico/pointer/
    App.java          入口
    MainFrame.java    界面
    Models.java       数据模型（班级/学生/记录）
    SerialPort.java   串口传输（\\.\COMn 直开，后台线程读）
    PicoLink.java     协议客户端（帧编解码 + 各命令）
    Export.java       xlsx（手写 OOXML）/ csv 导出
```

协议与 Flash 布局见仓库根目录 `docs/PROTOCOL.md`。
