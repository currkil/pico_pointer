package com.pico.pointer;

import javax.swing.*;
import java.awt.*;
import java.util.ArrayList;
import java.util.List;

/**
 * 右下角任务条（类似 PCL2 的启动提示）：
 *   - 从下往上堆叠，最下面是新来的
 *   - 蓝色底 + 深蓝色进度填充
 *   - 不确定进度时来回滚动
 */
public final class TaskBar {

    public static final class Task {
        final JPanel card;
        final String name;

        Task(JPanel card, String name) {
            this.card = card;
            this.name = name;
        }

        public void setProgress(double p) {
            SwingUtilities.invokeLater(() -> {
                ProgressFill f = (ProgressFill) card.getClientProperty("fill");
                if (f != null) {
                    f.setPercent(p);
                    card.repaint();
                }
            });
        }

        public void setIndeterminate() {
            SwingUtilities.invokeLater(() -> {
                ProgressFill f = (ProgressFill) card.getClientProperty("fill");
                if (f != null) {
                    f.setIndeterminate(true);
                    card.repaint();
                }
            });
        }

        public void done() {
            close(600);
        }

        public void fail(String why) {
            SwingUtilities.invokeLater(() -> {
                ProgressFill f = (ProgressFill) card.getClientProperty("fill");
                if (f != null) f.setFailed(true);
                card.repaint();
            });
            close(2500);
        }

        private void close(int delayMs) {
            Timer t = new Timer(delayMs, e -> {
                Container parent = card.getParent();
                if (parent != null) {
                    parent.remove(card);
                    parent.revalidate();
                    parent.repaint();
                    JFrame f = (JFrame) SwingUtilities.getWindowAncestor(stack);
                    if (f != null) reposition(f);
                }
            });
            t.setRepeats(false);
            t.start();
        }
    }

    /** 蓝色底、深蓝填充的进度条 */
    static final class ProgressFill extends JComponent {
        private double percent = 0;
        private boolean indeterminate = false;
        private boolean failed = false;
        private int scroll = 0;
        private final Timer anim;

        ProgressFill() {
            anim = new Timer(40, e -> {
                if (indeterminate) {
                    scroll = (scroll + 6) % 200;
                    repaint();
                }
            });
            anim.start();
        }

        void setPercent(double p) {
            percent = Math.max(0, Math.min(1, p));
        }

        void setIndeterminate(boolean b) {
            indeterminate = b;
        }

        void setFailed(boolean b) {
            failed = b;
        }

        @Override
        protected void paintComponent(Graphics g) {
            Graphics2D g2 = (Graphics2D) g.create();
            g2.setRenderingHint(RenderingHints.KEY_ANTIALIASING, RenderingHints.VALUE_ANTIALIAS_ON);
            int w = getWidth(), h = getHeight();

            g2.setColor(new Color(0x2E, 0x6B, 0xD8));   // 长条蓝色
            g2.fillRoundRect(0, 0, w, h, h, h);

            g2.setColor(failed ? new Color(0xB0, 0x2E, 0x2E) : new Color(0x14, 0x33, 0x66)); // 深蓝
            if (indeterminate) {
                int bw = w / 3;
                int x = (scroll * (w + bw) / 200) - bw;
                g2.fillRoundRect(x, 0, bw, h, h, h);
            } else {
                g2.fillRoundRect(0, 0, (int) (w * percent), h, h, h);
            }
            g2.dispose();
        }
    }

    private static JPanel stack;

    private TaskBar() {
    }

    /** 绑定到主窗口，创建右下角容器 */
    public static void install(JFrame frame) {
        stack = new JPanel();
        stack.setLayout(new BoxLayout(stack, BoxLayout.Y_AXIS));
        stack.setOpaque(false);

        JLayeredPane lp = frame.getLayeredPane();
        stack.setSize(320, 400);
        lp.add(stack, JLayeredPane.PALETTE_LAYER);

        frame.addComponentListener(new java.awt.event.ComponentAdapter() {
            @Override
            public void componentResized(java.awt.event.ComponentEvent e) {
                reposition(frame);
            }

            @Override
            public void componentMoved(java.awt.event.ComponentEvent e) {
                reposition(frame);
            }
        });
        reposition(frame);
    }

    /** 始终让最后一条贴住底部，新的把旧条往上顶 */
    private static void reposition(JFrame f) {
        if (stack == null) return;
        int h = Math.max(32, stack.getPreferredSize().height);
        int x = f.getWidth() - 340;
        int y = f.getHeight() - 70 - h;
        if (y < 0) y = 0;
        stack.setBounds(x, y, 320, h);
    }

    /** 新建一个任务条，返回句柄 */
    public static Task start(String title) {
        JPanel card = new JPanel(new BorderLayout(0, 2));
        card.setOpaque(false);
        card.setBorder(BorderFactory.createEmptyBorder(2, 0, 2, 0));

        JLabel label = new JLabel(" " + title);
        label.setForeground(Color.WHITE);
        label.setFont(new Font("Microsoft YaHei", Font.PLAIN, 12));

        ProgressFill fill = new ProgressFill();
        fill.setPreferredSize(new Dimension(300, 6));

        JPanel textBg = new JPanel(new BorderLayout()) {
            @Override
            protected void paintComponent(Graphics g) {
                Graphics2D g2 = (Graphics2D) g.create();
                g2.setColor(new Color(0x2E, 0x6B, 0xD8));
                g2.fillRoundRect(0, 0, getWidth(), getHeight(), 6, 6);
                g2.dispose();
            }
        };
        textBg.setOpaque(false);
        textBg.add(label, BorderLayout.CENTER);

        JPanel wrap = new JPanel(new BorderLayout(0, 1));
        wrap.setOpaque(false);
        wrap.add(textBg, BorderLayout.CENTER);
        wrap.add(fill, BorderLayout.SOUTH);
        card.add(wrap, BorderLayout.CENTER);
        card.putClientProperty("fill", fill);

        SwingUtilities.invokeLater(() -> {
            // 新的在下面：先 add 到顶部？BoxLayout 从上往下，所以要"最新在最下面"就 add 到末尾
            stack.add(card, stack.getComponentCount()); // 末尾 = 最下面（最新）
            stack.revalidate();
            stack.repaint();
            JFrame f = (JFrame) SwingUtilities.getWindowAncestor(stack);
            if (f != null) reposition(f);
        });
        return new Task(card, title);
    }
}
