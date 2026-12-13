package com.pico.pointer;

import javax.swing.*;
import javax.swing.table.DefaultTableModel;
import java.awt.*;
import java.io.File;
import java.time.Instant;
import java.util.ArrayList;
import java.util.List;

/** 主窗口 */
public class MainFrame extends JFrame {

    private final SerialPort port = new SerialPort();
    private PicoLink link = new PicoLink(port);

    private Models.ClassData current = new Models.ClassData();
    private final List<Models.Record> pending = new ArrayList<>();

    private final JComboBox<String> portBox = new JComboBox<>();
    private final JButton btnConnect = new JButton("连接");
    private final JLabel status = new JLabel("未连接");

    private final DefaultListModel<String> classModel = new DefaultListModel<>();
    private final JList<String> classList = new JList<>(classModel);
    private final List<Models.ClassData> classes = new ArrayList<>();

    private final DefaultTableModel studentModel = new DefaultTableModel(
            new Object[]{"学号", "姓名", "加分", "减分", "总分"}, 0) {
        @Override
        public boolean isCellEditable(int r, int c) {
            return false;
        }
    };
    private final JTable studentTable = new JTable(studentModel);

    private final DefaultTableModel recordModel = new DefaultTableModel(
            new Object[]{"序号", "学号", "姓名", "分数", "原因", "时间", "来源"}, 0) {
        @Override
        public boolean isCellEditable(int r, int c) {
            return false;
        }
    };
    private final JTable recordTable = new JTable(recordModel);

    private final JTextArea logArea = new JTextArea(6, 80);

    public MainFrame() {
        this(false);
    }

    public MainFrame(boolean debug) {
        super("课堂积分 · 配套软件" + (debug ? "（调试模式）" : ""));
        this.debug = debug;
        setDefaultCloseOperation(EXIT_ON_CLOSE);
        setSize(1180, 720);
        setLocationRelativeTo(null);
        buildUI();
        TaskBar.install(this);
        refreshPorts();
    }

    private final boolean debug;

    /** 双击 .pp 文件启动时带进来的待导入文件，连上设备后自动询问 */
    private File pendingPp;

    public void setPendingPp(File f) {
        this.pendingPp = f;
    }

    /** 主实例轮询：别的窗口双击 .pp 时，把文件接过来导入 */
    public void startPpWatcher() {
        Thread t = new Thread(() -> {
            while (true) {
                try {
                    String path = SingleInstance.takeRequest();
                    if (path != null && !path.isEmpty()) {
                        File f = new File(path);
                        SwingUtilities.invokeLater(() -> {
                            setPendingPp(f);
                            hintPendingPp();
                        });
                    }
                    Thread.sleep(800);
                } catch (InterruptedException e) {
                    return;
                } catch (Exception ignored) {
                }
            }
        }, "pp-watcher");
        t.setDaemon(true);
        t.start();
    }

    /** 双击 .pp 启动后给个明确提示，避免"打开了但什么都没发生" */
    public void hintPendingPp() {
        if (pendingPp == null) return;
        log("已载入工程文件: " + pendingPp.getAbsolutePath());

        String info;
        try {
            Models.ClassData d = PpFile.read(pendingPp);
            info = "班级：" + d.name + "\n学生：" + d.students.size() + " 人\n记录：" + d.records.size() + " 条";
        } catch (Exception ex) {
            JOptionPane.showMessageDialog(this,
                    "无法打开 .pp 文件：\n" + pendingPp.getAbsolutePath() + "\n\n" + ex.getMessage(),
                    "文件错误", JOptionPane.ERROR_MESSAGE);
            pendingPp = null;
            return;
        }

        boolean connected = port.isOpen();
        String tail = connected
                ? "设备已连接，点「确定」开始导入。"
                : "当前未连接设备。\n请先在上方选择 COM 口并点「连接」，连上后会自动询问是否导入。";
        setStatus("已载入 " + pendingPp.getName() + "，" + (connected ? "可直接导入" : "未连接设备"));

        JOptionPane.showMessageDialog(this,
                "已载入工程文件：\n" + pendingPp.getName() + "\n\n" + info + "\n\n" + tail,
                "工程文件已载入", JOptionPane.INFORMATION_MESSAGE);

        if (connected) {
            File f = pendingPp;
            pendingPp = null;
            importPp(f);
        }
    }

    // ------------------------------------------------------------ UI 构建

    /** 选一个支持中文的等宽/常规字体，日志才不会显示成方块 */
    private static Font pickCjkFont(int size) {
        String[] names = {"Microsoft YaHei", "微软雅黑", "SimSun", "宋体", "Dialog"};
        for (String n : names) {
            Font f = new Font(n, Font.PLAIN, size);
            if (f.getFamily().equalsIgnoreCase(n) || n.equals("Dialog")) return f;
        }
        return new Font(Font.MONOSPACED, Font.PLAIN, size);
    }

    private void buildUI() {
        setLayout(new BorderLayout(8, 8));
        ((JComponent) getContentPane()).setBorder(BorderFactory.createEmptyBorder(8, 8, 8, 8));

        // ---- 顶部 ----
        JPanel top = new JPanel(new FlowLayout(FlowLayout.LEFT, 8, 4));
        top.add(new JLabel("串口:"));
        portBox.setPreferredSize(new Dimension(110, 28));
        portBox.setEditable(true); // 列表没扫到也可以直接手输 COM5
        top.add(portBox);
        JButton btnRefresh = new JButton("刷新");
        btnRefresh.addActionListener(e -> refreshPorts());
        top.add(btnRefresh);
        btnConnect.addActionListener(e -> toggleConnect());
        top.add(btnConnect);
        JButton btnSet = new JButton("设置");
        btnSet.addActionListener(e -> openSettings());
        top.add(btnSet);
        JButton btnDiag = new JButton("诊断");
        btnDiag.addActionListener(e -> diagnose());
        if (debug) top.add(btnDiag);
        top.add(Box.createHorizontalStrut(20));
        top.add(status);
        add(top, BorderLayout.NORTH);

        // ---- 左侧班级 ----
        JPanel left = new JPanel(new BorderLayout(4, 4));
        left.setPreferredSize(new Dimension(230, 0));
        left.add(new JLabel("班级（Flash 里最多 8 个）"), BorderLayout.NORTH);
        left.add(new JScrollPane(classList), BorderLayout.CENTER);
        classList.addListSelectionListener(e -> {
            if (!e.getValueIsAdjusting()) {
                int i = classList.getSelectedIndex();
                if (i >= 0 && i < classes.size() && classes.get(i).valid) {
                    loadClass(classes.get(i).index);
                }
            }
        });

        JPanel leftBtns = new JPanel(new GridLayout(0, 1, 4, 4));
        JButton bNew = new JButton("新建班级");
        bNew.addActionListener(e -> createClass());
        JButton bActive = new JButton("设为当前班");
        bActive.addActionListener(e -> setActiveClass());
        JButton bReasons = new JButton("编辑原因表");
        bReasons.addActionListener(e -> editReasons());
        JButton bLoad = new JButton("从 Pico 重新读取");
        bLoad.addActionListener(e -> loadAll());
        leftBtns.add(bNew);
        leftBtns.add(bActive);
        leftBtns.add(bReasons);
        leftBtns.add(bLoad);
        left.add(leftBtns, BorderLayout.SOUTH);
        add(left, BorderLayout.WEST);

        // ---- 中间：学生表 + 记录表 ----
        JPanel center = new JPanel(new BorderLayout(4, 4));

        JPanel stuHead = new JPanel(new FlowLayout(FlowLayout.LEFT, 6, 2));
        stuHead.add(new JLabel("学生名单"));
        JButton bEditRoster = new JButton("编辑名单");
        bEditRoster.addActionListener(e -> editRoster());
        JButton bBurn = new JButton("刻录名单到 Pico");
        bBurn.addActionListener(e -> burnRoster());
        JButton bEditScore = new JButton("修改积分");
        bEditScore.addActionListener(e -> editScore());
        JButton bSavePico = new JButton("保存到 Pico");
        bSavePico.addActionListener(e -> saveToPico());
        stuHead.add(bEditRoster);
        stuHead.add(bBurn);
        stuHead.add(bEditScore);
        stuHead.add(bSavePico);
        center.add(stuHead, BorderLayout.NORTH);
        center.add(new JScrollPane(studentTable), BorderLayout.CENTER);

        // ---- 底部：流水账 ----
        JPanel bottom = new JPanel(new BorderLayout(4, 4));
        JPanel recHead = new JPanel(new FlowLayout(FlowLayout.LEFT, 6, 2));
        recHead.add(new JLabel("流水账（可回溯）"));
        JButton bExportXlsx = new JButton("导出 xlsx");
        bExportXlsx.addActionListener(e -> export(true));
        JButton bExportCsv = new JButton("导出 csv");
        bExportCsv.addActionListener(e -> export(false));
        JButton bDelClass = new JButton("删除此班级");
        bDelClass.setToolTipText("删除当前选中的班级（不可恢复）");
        bDelClass.addActionListener(e -> deleteCurrentClass());
        JButton bWipeAll = new JButton("抹除全部班级");
        bWipeAll.setToolTipText("清空 Pico 上所有班级（不可恢复）");
        bWipeAll.addActionListener(e -> wipeAllClasses());
        JButton bReburnFont = new JButton("重刻字库");
        bReburnFont.setToolTipText("收集所有班级的姓名与原因用字，重新刻录到设备");
        bReburnFont.addActionListener(e -> reburnFontAll());
        JButton bClear = new JButton("清空流水账");
        bClear.addActionListener(e -> clearRecords());
        JButton bExportPp = new JButton("导出 .pp");
        bExportPp.setToolTipText("把当前班级（名单+原因+流水账）存成一个 .pp 工程文件，双击即可导入");
        bExportPp.addActionListener(e -> exportPp());
        JButton bImportPp = new JButton("导入 .pp");
        bImportPp.addActionListener(e -> importPpDialog());
        recHead.add(bExportXlsx);
        recHead.add(bExportCsv);
        recHead.add(bExportPp);
        recHead.add(bImportPp);
        recHead.add(bDelClass);
        recHead.add(bWipeAll);
        recHead.add(bReburnFont);
        recHead.add(bClear);
        bottom.add(recHead, BorderLayout.NORTH);
        bottom.add(new JScrollPane(recordTable), BorderLayout.CENTER);
        bottom.setPreferredSize(new Dimension(0, 260));

        center.add(bottom, BorderLayout.SOUTH);
        add(center, BorderLayout.CENTER);

        // ---- 最底部：操作日志（仅调试模式显示） ----
        if (debug) {
            JPanel logPanel = new JPanel(new BorderLayout(2, 2));
            logArea.setEditable(false);
            logArea.setFont(pickCjkFont(12));
            logArea.setLineWrap(true);
            logPanel.add(new JLabel("操作日志"), BorderLayout.NORTH);
            logPanel.add(new JScrollPane(logArea), BorderLayout.CENTER);
            logPanel.setPreferredSize(new Dimension(0, 110));
            add(logPanel, BorderLayout.SOUTH);
        }
    }

    // ------------------------------------------------------------ 工具

    private void refreshPorts() {
        List<String> ports = SerialPort.listPorts();
        portBox.removeAllItems();
        for (String p : ports) portBox.addItem(p);
        if (ports.isEmpty()) portBox.addItem("COM3");
    }

    private void setStatus(String s) {
        SwingUtilities.invokeLater(() -> status.setText(s));
    }

    /** 往操作日志里追加一行（线程安全，带时间） */
    /** 设置：重试次数 / 超时 / 每批读取条数 */
    private void openSettings() {
        JSpinner spRetry = new JSpinner(new SpinnerNumberModel(Settings.retry, 1, 10, 1));
        JSpinner spTimeout = new JSpinner(new SpinnerNumberModel(Settings.timeoutMs, 500, 30000, 500));
        JSpinner spBatch = new JSpinner(new SpinnerNumberModel(Settings.readBatch, 1, 20, 1));

        JPanel p = new JPanel(new GridLayout(0, 2, 8, 8));
        p.add(new JLabel("读取重试次数（越大越稳、越慢）")); p.add(spRetry);
        p.add(new JLabel("单帧超时(ms)")); p.add(spTimeout);
        p.add(new JLabel("每次读取条数（越小越稳）")); p.add(spBatch);

        int r = JOptionPane.showConfirmDialog(this, p, "设置", JOptionPane.OK_CANCEL_OPTION);
        if (r != JOptionPane.OK_OPTION) return;
        Settings.retry = (Integer) spRetry.getValue();
        Settings.timeoutMs = (Integer) spTimeout.getValue();
        Settings.readBatch = (Integer) spBatch.getValue();
        Settings.save();
        log("设置已保存: 重试 " + Settings.retry + " 次 / 超时 " + Settings.timeoutMs
                + "ms / 每批 " + Settings.readBatch + " 条");
    }

    private void log(String s) {
        String line = java.time.LocalTime.now().withNano(0) + "  " + s + "\n";
        SwingUtilities.invokeLater(() -> {
            logArea.append(line);
            logArea.setCaretPosition(logArea.getDocument().getLength());
        });
        System.out.print(line);
    }

    private void runAsync(String what, ThrowingRunnable action) {
        setStatus(what + " …");
        log("开始: " + what);
        final TaskBar.Task task = TaskBar.start(what);
        task.setIndeterminate();
        new Thread(() -> {
            try {
                action.run();
                setStatus("就绪");
                log("完成: " + what);
                task.done();
            } catch (Exception ex) {
                setStatus("失败: " + what);
                log("失败: " + what + " -> " + ex.getMessage());
                task.fail(what);
                SwingUtilities.invokeLater(() -> JOptionPane.showMessageDialog(this,
                        ex.getMessage(), what + " 失败", JOptionPane.ERROR_MESSAGE));
            }
        }, "io").start();
    }

    private interface ThrowingRunnable {
        void run() throws Exception;
    }

    /** 操作前确认已经加载了某个班级 */
    private boolean requireClass() {
        if (!current.valid) {
            JOptionPane.showMessageDialog(this,
                    "请先在左边选一个班级（或点「新建班级」）。");
            return false;
        }
        return true;
    }

    private PicoLink requireLink() throws Exception {
        if (!port.isOpen()) throw new Exception("请先连接 Pico");
        return link;
    }

    /** 诊断：把几条关键命令的原始应答打进日志 */
    private void diagnose() {
        runAsync("诊断", () -> {
            PicoLink l = requireLink();
            byte[] ping = l.rawExchange(PicoLink.CMD_PING, null, 1500);
            log("PING     原始(" + ping.length + "B): " + hex(ping));
            byte[] info = l.rawExchange(PicoLink.CMD_INFO, null, 1500);
            log("INFO     原始(" + info.length + "B): " + hex(info));
            byte[] list = l.rawExchange(PicoLink.CMD_CLASS_LIST, null, 2000);
            log("CLASSLIST 原始(" + list.length + "B): " + hex(list));

            PicoLink.Info inf = l.info();
            log("INFO: 当前班=" + inf.activeClass + " 班级数=" + inf.classCount                    + " 学生数=" + inf.studentCount + " 记录数=" + inf.recordCount
                    + " 上电次数=" + inf.bootCount
                    + " Flash自检=0x" + String.format("%02X", inf.flashCode)
                    + "(" + decodeFlash(inf.flashCode) + ")"
                    + " SR1=0x" + String.format("%02X", inf.sr1)
                    + "->0x" + String.format("%02X", inf.sr1After)
                    + " SR3=0x" + String.format("%02X", inf.sr3)
                    + " 写后WEL=0x" + String.format("%02X", inf.welAfter)
                    + " 回读=" + String.format("%02X %02X %02X", inf.rb0, inf.rb1, inf.rb2)
                    + " 设备时间=" + inf.deviceTime);
            log("用户字库: " + l.fontCount() + " 字");
        });
    }

    private static String hex(byte[] d) {
        StringBuilder sb = new StringBuilder();
        for (byte b : d) sb.append(String.format("%02X", b));
        return sb.toString();
    }

    /** 把固件 Flash 自检的分阶段码翻译成人话 */
    private static String decodeFlash(int code) {
        StringBuilder sb = new StringBuilder();
        sb.append((code & 0x10) != 0 ? "状态寄存器可读" : "状态寄存器读不出");
        sb.append((code & 0x01) != 0 ? " / 写使能OK" : " / 写使能失败(WEL没置位)");
        sb.append((code & 0x02) != 0 ? " / 擦除OK" : " / 擦除失败(不是FF)");
        sb.append((code & 0x04) != 0 ? " / 3字节编程OK" : " / 3字节编程失败");
        if ((code & 0x08) != 0) sb.append(" / 4字节地址可用(需切换模式)");
        return sb.toString();
    }

    // ------------------------------------------------------------ 连接

    private void toggleConnect() {
        if (port.isOpen()) {
            link.close();
            btnConnect.setText("连接");
            setStatus("已断开");
            return;
        }
        Object sel = portBox.isEditable() ? portBox.getEditor().getItem() : portBox.getSelectedItem();
        String p = sel == null ? "" : sel.toString().trim();
        if (p.isEmpty()) return;
        runAsync("连接 " + p, () -> {
            try {
                port.open(p);
                link = new PicoLink(port);
                link.ping();
                link.setTime(Instant.now().getEpochSecond());
                SwingUtilities.invokeLater(() -> btnConnect.setText("断开"));
                loadAllBlocking();

                // 双击 .pp 启动的情况：连上后立刻询问是否导入
                if (pendingPp != null) {
                    File f = pendingPp;
                    pendingPp = null;
                    SwingUtilities.invokeLater(() -> importPp(f));
                }
            } catch (Exception ex) {
                // 连接失败必须复位状态，否则界面会一直卡在“连接中”
                port.close();
                SwingUtilities.invokeLater(() -> btnConnect.setText("连接"));
                throw ex;
            }
        });
    }

    // ------------------------------------------------------------ 加载

    private void loadAll() {
        runAsync("读取设备数据", this::loadAllBlocking);
    }

    private void loadAllBlocking() throws Exception {
        PicoLink l = requireLink();
        List<Models.ClassData> list = l.classList();
        PicoLink.Info info = l.info();

        SwingUtilities.invokeLater(() -> {
            classes.clear();
            classes.addAll(list);
            classModel.clear();
            for (Models.ClassData c : list) {
                classModel.addElement((c.valid ? "● " : "○ ") + c.index + "  " + (c.valid ? c.name : "（空）"));
            }
            if (info.activeClass < classModel.size()) classList.setSelectedIndex(info.activeClass);
        });

        int active = info.activeClass;
        if (active < list.size() && list.get(active).valid) {
            loadClassBlocking(active);
        }
    }

    private void loadClass(int idx) {
        runAsync("读取班级 " + idx, () -> loadClassBlocking(idx));
    }

    private void loadClassBlocking(int idx) throws Exception {
        PicoLink l = requireLink();
        Models.ClassData c = l.classGet(idx);
        c.students.addAll(l.students(idx, c.studentCount));
        long n = l.recordCount(idx);
        c.records.addAll(l.records(idx, n));
        log("班级 " + idx + " 读取完成: " + c.name + " / " + c.students.size() + " 人 / "
                + c.records.size() + " 条记录");

        SwingUtilities.invokeLater(() -> {
            current = c;
            refreshTables();
        });
    }

    private void refreshTables() {
        studentModel.setRowCount(0);
        for (Models.Student s : current.students) {
            studentModel.addRow(new Object[]{
                    s.id, s.name, current.plus(s.id), current.minus(s.id), current.total(s.id)
            });
        }
        for (Models.Record r : pending) {
            Models.Student s = current.find(r.studentId);
            studentModel.addRow(new Object[]{
                    r.studentId, s == null ? "?" : s.name, "", "", "待保存 " + r.delta
            });
        }

        recordModel.setRowCount(0);
        java.time.format.DateTimeFormatter fmt = java.time.format.DateTimeFormatter
                .ofPattern("MM-dd HH:mm:ss").withZone(java.time.ZoneId.systemDefault());
        for (Models.Record r : current.records) {
            Models.Student s = current.find(r.studentId);
            recordModel.addRow(new Object[]{
                    r.seq, r.studentId, s == null ? "?" : s.name,
                    (r.delta > 0 ? "+" : "") + r.delta,
                    (r.reason >= 0 && r.reason < 10) ? current.reasonText(r.reason) : "",
                    r.timestamp == 0 ? "" : fmt.format(Instant.ofEpochSecond(r.timestamp)),
                    r.fromPc() ? "PC修正" : "键盘"
            });
        }
        setTitle("课堂积分 · " + current.name + "（" + current.students.size() + " 人 / "
                + current.records.size() + " 条记录）");
    }

    // ------------------------------------------------------------ 班级

    private void createClass() {
        if (!port.isOpen()) {
            JOptionPane.showMessageDialog(this, "请先连接 Pico。");
            return;
        }
        if (classes.isEmpty()) {
            JOptionPane.showMessageDialog(this, "还没读到班级列表，先点「从 Pico 重新读取」。");
            return;
        }
        int slot = -1;
        for (Models.ClassData c : classes) {
            if (!c.valid) {
                slot = c.index;
                break;
            }
        }
        if (slot < 0) {
            JOptionPane.showMessageDialog(this, "8 个位置都占满了，请先覆盖某个班级。");
            return;
        }
        String name = JOptionPane.showInputDialog(this, "班级名称：", "新建班级", JOptionPane.PLAIN_MESSAGE);
        if (name == null || name.trim().isEmpty()) return;
        final int fSlot = slot;
        runAsync("新建班级", () -> {
            requireLink().classCreate(fSlot, name.trim());
            // 顺手写一份默认原因表，否则 Pico 上"选择原因"这一步会被跳过
            String[] plus = Models.ClassData.emptyReasons();
            String[] minus = Models.ClassData.emptyReasons();
            plus[0] = "回答问题";
            plus[1] = "上课专心";
            minus[0] = "上课不专心";
            requireLink().classSetReasons(fSlot, plus, minus, 2, 1);
            log("班级创建成功: 槽位 " + fSlot + ", 名称 " + name + "（已写入默认原因表）");
            loadAllBlocking();
        });
    }

    private void setActiveClass() {
        int i = classList.getSelectedIndex();
        if (i < 0 || i >= classes.size()) return;
        runAsync("切换当前班", () -> {
            requireLink().classSetActive(classes.get(i).index);
            loadAllBlocking();
        });
    }

    private void editReasons() {
        if (!requireClass()) return;

        JTextField[] plus = new JTextField[10];
        JTextField[] minus = new JTextField[10];

        // 左右两列，每行：标签 + 输入框（输入框固定宽度，能正常输入）
        JPanel cols = new JPanel(new GridLayout(1, 2, 16, 0));

        JPanel leftCol = new JPanel(new GridLayout(0, 1, 4, 4));
        leftCol.add(new JLabel("— 加分原因 —"));
        for (int i = 0; i < 10; i++) {
            plus[i] = new JTextField(current.reasonPlus[i], 12);
            plus[i].setPreferredSize(new Dimension(220, 26));
            leftCol.add(rowOf("原因 " + (i + 1) + ":", plus[i]));
        }

        JPanel rightCol = new JPanel(new GridLayout(0, 1, 4, 4));
        rightCol.add(new JLabel("— 减分原因 —"));
        for (int i = 0; i < 10; i++) {
            minus[i] = new JTextField(current.reasonMinus[i], 12);
            minus[i].setPreferredSize(new Dimension(220, 26));
            rightCol.add(rowOf("原因 " + (i + 1) + ":", minus[i]));
        }

        cols.add(leftCol);
        cols.add(rightCol);

        JScrollPane sc = new JScrollPane(cols);
        sc.setPreferredSize(new Dimension(620, 430));

        int r = JOptionPane.showConfirmDialog(this, sc, "编辑原因表（留空表示不用）",
                JOptionPane.OK_CANCEL_OPTION);
        if (r != JOptionPane.OK_OPTION) return;

        String[] a = new String[10];
        String[] b = new String[10];
        int ac = 0, bc = 0;
        for (int i = 0; i < 10; i++) {
            a[i] = plus[i].getText().trim();
            b[i] = minus[i].getText().trim();
            if (!a[i].isEmpty()) ac = i + 1;
            if (!b[i].isEmpty()) bc = i + 1;
        }
        final int fac = ac, fbc = bc;
        runAsync("保存原因表", () -> {
            requireLink().classSetReasons(current.index, a, b, fac, fbc);
            log("原因表已写入: 加分 " + fac + " 条 / 减分 " + fbc + " 条");
            loadClassBlocking(current.index);
        });
    }

    private static JPanel rowOf(String label, JTextField field) {
        JPanel row = new JPanel(new FlowLayout(FlowLayout.LEFT, 6, 0));
        JLabel l = new JLabel(label);
        l.setPreferredSize(new Dimension(58, 24));
        row.add(l);
        row.add(field);
        return row;
    }

    // ------------------------------------------------------------ 名单

    private void editRoster() {
        if (!requireClass()) return;
        JTextArea area = new JTextArea(16, 30);
        area.setFont(pickCjkFont(14));
        StringBuilder sb = new StringBuilder();
        for (Models.Student s : current.students) sb.append(s.id).append(' ').append(s.name).append('\n');
        area.setText(sb.toString());
        JPanel p = new JPanel(new BorderLayout(4, 4));
        p.add(new JLabel("每行一个：学号 姓名（不给学号会自动从 1 排；最多 " + PicoLink.MAX_STUDENTS + " 人）"),
                BorderLayout.NORTH);
        p.add(new JScrollPane(area), BorderLayout.CENTER);
        int r = JOptionPane.showConfirmDialog(this, p, "编辑名单", JOptionPane.OK_CANCEL_OPTION);
        if (r != JOptionPane.OK_OPTION) return;

        List<Models.Student> list = new ArrayList<>();
        int autoId = 1;
        for (String raw : area.getText().split("\\R")) {
            // 全角空格、制表符、连续空格都当分隔符
            String line = raw.replace('\u3000', ' ').replace('\t', ' ').trim();
            if (line.isEmpty()) continue;

            String[] parts = line.split("\\s+");
            int id;
            String name;
            if (parts.length >= 2 && parts[0].matches("\\d+")) {
                id = Integer.parseInt(parts[0]);
                name = line.substring(line.indexOf(parts[0]) + parts[0].length()).trim();
            } else {
                // 没写学号：整行当姓名，学号自动递增
                id = autoId;
                name = line;
            }
            if (name.isEmpty()) continue;
            list.add(new Models.Student(id, name));
            autoId = id + 1;
            if (list.size() >= PicoLink.MAX_STUDENTS) break;
        }

        if (list.isEmpty() && !area.getText().trim().isEmpty()) {
            JOptionPane.showMessageDialog(this,
                    "没解析出任何学生。\n每行格式：学号 姓名（例如：1 张三）",
                    "名单格式不对", JOptionPane.WARNING_MESSAGE);
            return;
        }

        current.students = list;
        refreshTables();
        log("名单已在本地修改: " + list.size() + " 人（还没写进设备）");

        // 改完直接问一句要不要立刻刻录，避免"编辑完好像没用"
        int b = JOptionPane.showConfirmDialog(this,
                "名单已修改为 " + list.size() + " 人。\n现在刻录到 Pico 吗？",
                "刻录名单", JOptionPane.YES_NO_OPTION);
        if (b == JOptionPane.YES_OPTION) burnRoster();
    }

    private void burnRoster() {
        if (!requireClass()) return;
        if (current.students.isEmpty()) {
            JOptionPane.showMessageDialog(this, "名单是空的。");
            return;
        }
        int r = JOptionPane.showConfirmDialog(this,
                "把 " + current.students.size() + " 个学生刻录到班级 " + current.index + "？\n（会覆盖 Pico 上该班的旧名单）",
                "确认刻录", JOptionPane.OK_CANCEL_OPTION);
        if (r != JOptionPane.OK_OPTION) return;
        runAsync("刻录名单", () -> {
            PicoLink l = requireLink();
            l.burnStudents(current.index, current.students);
            log("名单已刻录: " + current.students.size() + " 人");

            // 顺手把这批姓名用字 + 原因表用字做成点阵刻进设备
            java.util.List<String> texts = new ArrayList<>();
            for (Models.Student s : current.students) texts.add(s.name);
            for (String s : current.reasonPlus) if (s != null) texts.add(s);
            for (String s : current.reasonMinus) if (s != null) texts.add(s);

            java.util.Map<Integer, byte[]> glyphs = GlyphGen.collect(texts);
            log("姓名/原因用字: " + glyphs.size() + " 个，生成点阵并上传…");
            if (!glyphs.isEmpty()) {
                l.fontBegin();
                int n = l.fontUpload(glyphs);
                int total = l.fontEnd();
                log("字库已刻录: " + n + " 字（设备共 " + total + " 字）");
            } else {
                log("名单里没有汉字，跳过字库");
            }

            loadClassBlocking(current.index);
        });
    }

    // ------------------------------------------------------------ 改分

    private void editScore() {
        if (!requireClass()) return;
        int row = studentTable.getSelectedRow();
        if (row < 0 || row >= current.students.size()) {
            JOptionPane.showMessageDialog(this, "先在名单里选中一个学生。");
            return;
        }
        Models.Student s = current.students.get(row);
        int total = current.total(s.id);
        String v = JOptionPane.showInputDialog(this,
                s.id + " " + s.name + " 当前总分 " + total + "，输入新的总分：",
                "修改积分", JOptionPane.PLAIN_MESSAGE);
        if (v == null) return;
        int want;
        try {
            want = Integer.parseInt(v.trim());
        } catch (NumberFormatException e) {
            JOptionPane.showMessageDialog(this, "请输入整数。");
            return;
        }
        int delta = want - total;
        if (delta == 0) return;

        Models.Record rec = new Models.Record();
        rec.studentId = s.id;
        rec.delta = delta;
        rec.reason = 0xFF;
        rec.flags = 1; // PC 修正
        rec.timestamp = Instant.now().getEpochSecond();
        pending.add(rec);
        refreshTables();
        setStatus("已加入待保存队列（" + pending.size() + " 条），点「保存到 Pico」写入");
    }

    private void saveToPico() {
        if (!requireClass()) return;
        if (pending.isEmpty()) {
            JOptionPane.showMessageDialog(this, "没有待保存的修改。");
            return;
        }
        runAsync("保存到 Pico", () -> {
            requireLink().appendRecords(current.index, pending);
            pending.clear();
            loadClassBlocking(current.index);
        });
    }

    // ------------------------------------------------------------ 导出 / 清空

    private void export(boolean xlsx) {
        JFileChooser fc = new JFileChooser();
        String safe = current.name.replaceAll("[\\\\/:*?\"<>|]", "_");
        fc.setSelectedFile(new File("积分表_" + safe + (xlsx ? ".xlsx" : ".csv")));
        if (fc.showSaveDialog(this) != JFileChooser.APPROVE_OPTION) return;
        File f = fc.getSelectedFile();
        try {
            if (xlsx) {
                List<String> names = List.of("积分汇总", "流水账");
                List<List<String[]>> sheets = List.of(
                        Export.summaryRows(current),
                        Export.recordRows(current));
                Export.writeXlsx(f, names, sheets);
            } else {
                Export.writeCsv(f, Export.summaryRows(current));
            }
            setStatus("已导出: " + f.getAbsolutePath());
            JOptionPane.showMessageDialog(this, "已导出:\n" + f.getAbsolutePath());
        } catch (Exception ex) {
            JOptionPane.showMessageDialog(this, ex.getMessage(), "导出失败", JOptionPane.ERROR_MESSAGE);
        }
    }

    // ------------------------------------------------------------ .pp 工程文件

    private void exportPp() {
        if (!requireClass()) return;
        JFileChooser fc = new JFileChooser();
        String safe = current.name.replaceAll("[\\\\/:*?\"<>|]", "_");
        fc.setSelectedFile(new File(safe + ".pp"));
        fc.setFileFilter(new javax.swing.filechooser.FileNameExtensionFilter("积分工程文件 (*.pp)", "pp"));
        if (fc.showSaveDialog(this) != JFileChooser.APPROVE_OPTION) return;

        File f = fc.getSelectedFile();
        if (!f.getName().toLowerCase().endsWith(".pp")) f = new File(f.getAbsolutePath() + ".pp");
        try {
            PpFile.write(f, current);
            setStatus("已导出工程: " + f.getAbsolutePath());
            JOptionPane.showMessageDialog(this,
                    "已导出:\n" + f.getAbsolutePath() + "\n\n以后双击这个文件就能一键导入。");
        } catch (Exception ex) {
            JOptionPane.showMessageDialog(this, ex.getMessage(), "导出失败", JOptionPane.ERROR_MESSAGE);
        }
    }

    private void importPpDialog() {
        JFileChooser fc = new JFileChooser();
        fc.setFileFilter(new javax.swing.filechooser.FileNameExtensionFilter("积分工程文件 (*.pp)", "pp"));
        if (fc.showOpenDialog(this) != JFileChooser.APPROVE_OPTION) return;
        importPp(fc.getSelectedFile());
    }

    /** 双击 .pp 或点「导入 .pp」走这里：读文件 → 在设备上新建班级并写入全部数据 */
    public void importPp(File f) {
        if (!f.exists()) {
            JOptionPane.showMessageDialog(this, "文件不存在:\n" + f.getAbsolutePath(), "导入失败",
                    JOptionPane.ERROR_MESSAGE);
            return;
        }
        Models.ClassData data;
        try {
            data = PpFile.read(f);
        } catch (Exception ex) {
            JOptionPane.showMessageDialog(this, ex.getMessage(), "导入失败", JOptionPane.ERROR_MESSAGE);
            return;
        }

        int r = JOptionPane.showConfirmDialog(this,
                "导入工程：" + f.getName() + "\n\n"
                        + "班级：" + data.name + "\n"
                        + "学生：" + data.students.size() + " 人\n"
                        + "记录：" + data.records.size() + " 条\n\n"
                        + "会在 Pico 上新建一个班级并写入全部数据，继续吗？",
                "导入 .pp", JOptionPane.YES_NO_OPTION);
        if (r != JOptionPane.YES_OPTION) return;

        if (link == null || !port.isOpen()) {
            JOptionPane.showMessageDialog(this, "请先连接 Pico 再导入。", "未连接",
                    JOptionPane.WARNING_MESSAGE);
            return;
        }

        // 有班级时让用户选：新建，还是覆盖某个已有班级
        int overwriteSlot = -1;
        try {
            List<Models.ClassData> exist = requireLink().classList();
            List<Models.ClassData> valids = new ArrayList<>();
            for (Models.ClassData c : exist) if (c.valid) valids.add(c);
            if (!valids.isEmpty()) {
                Object[] opts = new Object[valids.size() + 1];
                opts[0] = "新建班级";
                for (int i = 0; i < valids.size(); i++) opts[i + 1] = "覆盖: " + valids.get(i).name;
                Object sel = JOptionPane.showInputDialog(this, "导入方式：", "导入 .pp",
                        JOptionPane.QUESTION_MESSAGE, null, opts, opts[0]);
                if (sel == null) return;
                int k = java.util.Arrays.asList(opts).indexOf(sel);
                if (k > 0) overwriteSlot = valids.get(k - 1).index;
            }
        } catch (Exception e) {
            JOptionPane.showMessageDialog(this, "读取设备班级失败：" + e.getMessage(), "导入失败",
                    JOptionPane.ERROR_MESSAGE);
            return;
        }
        final int fOverwrite = overwriteSlot;

        runAsync("导入 .pp", () -> {
            PicoLink l = requireLink();

            int slot;
            if (fOverwrite >= 0) {
                // 覆盖模式：清空原班级的流水账和名单，再写入新内容
                slot = fOverwrite;
                l.clearRecords(slot);
                l.burnStudents(slot, data.students);
                log("覆盖班级: " + data.name + " -> 槽位 " + slot);
            } else {
                List<Models.ClassData> all = l.classList();
                slot = -1;
                for (int i = 0; i < all.size(); i++) {
                    if (!all.get(i).valid) { slot = i; break; }
                }
                if (slot < 0) throw new Exception("没有空槽位了，请先删除一个班级，或选择覆盖。");
            }

            // 擦 Flash 时 USB 会短暂停顿，应答可能丢失 —— 失败就复查一次再决定
            try {
                if (fOverwrite < 0) l.classCreate(slot, data.name);
            } catch (Exception e) {
                List<Models.ClassData> again = l.classList();
                boolean created = slot < again.size() && again.get(slot).valid
                        && data.name.equals(again.get(slot).name);
                if (!created) throw e;
                log("班级已创建（应答丢失，已复查确认）");
            }
            String[] plus = new String[10];
            String[] minus = new String[10];
            int pc = 0, mc = 0;
            for (int i = 0; i < 10; i++) {
                plus[i] = data.reasonPlus[i] == null ? "" : data.reasonPlus[i];
                minus[i] = data.reasonMinus[i] == null ? "" : data.reasonMinus[i];
                if (!plus[i].isEmpty()) pc = i + 1;
                if (!minus[i].isEmpty()) mc = i + 1;
            }
            l.classSetReasons(slot, plus, minus, pc, mc);
            l.burnStudents(slot, data.students);
            if (!data.records.isEmpty()) l.appendRecords(slot, data.records);
            l.classSetActive(slot);

            log("工程已导入: " + data.name + " -> 槽位 " + slot
                    + "（" + data.students.size() + " 人 / " + data.records.size() + " 条）");
            loadAllBlocking();
            loadClassBlocking(slot);
        });
    }

    /** 删除当前选中的班级 */
    private void deleteCurrentClass() {
        if (!requireClass()) return;
        int r = JOptionPane.showConfirmDialog(this,
                "确定删除班级「" + current.name + "」吗？\n名单、原因表、流水账都会消失，不可恢复。",
                "删除班级", JOptionPane.YES_NO_OPTION, JOptionPane.WARNING_MESSAGE);
        if (r != JOptionPane.YES_OPTION) return;

        final int slot = current.index;
        runAsync("删除班级", () -> {
            requireLink().deleteClass(slot);
            log("已删除班级: " + slot);
            loadAllBlocking();
        });
    }

    /** 一键抹除所有班级 */
    private void wipeAllClasses() {
        int r = JOptionPane.showConfirmDialog(this,
                "确定要抹除 Pico 上【所有班级】吗？\n\n名单、原因表、流水账会全部清空，且不可恢复。\n（字库不受影响）",
                "抹除全部班级", JOptionPane.YES_NO_OPTION, JOptionPane.WARNING_MESSAGE);
        if (r != JOptionPane.YES_OPTION) return;

        runAsync("抹除全部班级", () -> {
            requireLink().clearAllClasses();
            log("已抹除所有班级");
            loadAllBlocking();
        });
    }

    /** 重刻字库：收集所有班级的姓名 + 原因表用字，一次性重新刻录 */
    private void reburnFontAll() {
        runAsync("重刻字库", () -> {
            PicoLink l = requireLink();
            List<Models.ClassData> all = l.classList();

            List<String> texts = new ArrayList<>();
            for (Models.ClassData c : all) {
                if (!c.valid) continue;
                Models.ClassData full = l.classGet(c.index);
                for (Models.Student s : full.students) texts.add(s.name);
                for (String s : full.reasonPlus) if (s != null) texts.add(s);
                for (String s : full.reasonMinus) if (s != null) texts.add(s);
            }

            java.util.Map<Integer, byte[]> glyphs = GlyphGen.collect(texts);
            log("重刻字库: 收集到 " + glyphs.size() + " 个用字");
            if (glyphs.isEmpty()) return;

            l.fontBegin();
            int n = l.fontUpload(glyphs);
            int total = l.fontEnd();
            log("字库已重刻: " + n + " 字（设备共 " + total + " 字）");
        });
    }

    private void clearRecords() {        if (!requireClass()) return;
        int r = JOptionPane.showConfirmDialog(this,
                "清空班级「" + current.name + "」的全部流水账？\n（总分也会归零，不可恢复）",
                "确认清空", JOptionPane.OK_CANCEL_OPTION);
        if (r != JOptionPane.OK_OPTION) return;
        runAsync("清空流水账", () -> {
            requireLink().clearRecords(current.index);
            loadClassBlocking(current.index);
        });
    }
}
