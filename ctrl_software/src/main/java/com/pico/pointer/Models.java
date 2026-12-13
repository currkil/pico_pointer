package com.pico.pointer;

import java.util.ArrayList;
import java.util.List;

/** 数据模型：与固件 Flash 布局一一对应 */
public final class Models {

    /** 学生：学号 + 姓名（最多 50 人/班） */
    public static class Student {
        public int id;
        public String name;

        public Student() {
            this(0, "");
        }

        public Student(int id, String name) {
            this.id = id;
            this.name = name == null ? "" : name;
        }

        @Override
        public String toString() {
            return id + " " + name;
        }
    }

    /** 一条流水账记录 */
    public static class Record {
        public long seq;
        public int studentId;
        public int delta;
        public int reason;
        public int flags;     // bit0: 来自 PC 修正
        public long timestamp;

        public boolean fromPc() {
            return (flags & 1) != 0;
        }
    }

    /** 一个班级：名单 + 原因表 + 流水账 */
    public static class ClassData {
        public int index;
        public boolean valid;
        public String name = "";
        public int studentCount;
        public long recordCount;
        public int reasonPlusCount;
        public int reasonMinusCount;
        public String[] reasonPlus = emptyReasons();
        public String[] reasonMinus = emptyReasons();

        public List<Student> students = new ArrayList<>();
        public List<Record> records = new ArrayList<>();

        public static String[] emptyReasons() {
            String[] r = new String[10];
            for (int i = 0; i < r.length; i++) r[i] = "";
            return r;
        }

        /** 某个学生当前总分（所有流水账累加） */
        public int total(int studentId) {
            int t = 0;
            for (Record r : records) {
                if (r.studentId == studentId) t += r.delta;
            }
            return t;
        }

        public int plus(int studentId) {
            int t = 0;
            for (Record r : records) {
                if (r.studentId == studentId && r.delta > 0) t += r.delta;
            }
            return t;
        }

        public int minus(int studentId) {
            int t = 0;
            for (Record r : records) {
                if (r.studentId == studentId && r.delta < 0) t += r.delta;
            }
            return t;
        }

        public String reasonText(int idx) {
            if (idx < 0 || idx >= 10) return "";
            String s = reasonPlus[idx];
            return s == null ? "" : s;
        }

        public Student find(int id) {
            for (Student s : students) {
                if (s.id == id) return s;
            }
            return null;
        }
    }
}
