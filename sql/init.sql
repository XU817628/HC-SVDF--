-- HC-SVDF 最小可运行版：数据库初始化脚本（MySQL）

CREATE DATABASE IF NOT EXISTS hcsvdf_demo DEFAULT CHARACTER SET utf8mb4;

-- 表结构由服务端启动时自动创建（hcsvdf_alarm_record）
-- 你也可以在这里手工创建，但建议以服务端的 ORM Create() 输出为准。

