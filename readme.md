# 中国科学院大学C语言五子棋

---


## 编译：

- `mingw32-make.exe`



## 运行： 
- `./main.exe`

## attention 
- when ***input*** : we input 1-15

- when ***check*** in program,we use 0-14



## 已完成：

### 棋盘与显示
- `initboard()`
- `displayboard()`

### 输入与合法性
- `input_move()`
- `is_in_board()`
- `is_legal_move()`

### 棋形判断
- `count_continues()` 连续棋子数目
- `five_check()`五连检查
- `analyze_line(int row, int col, int color, int dx, int dy, PatternStat *out);` // 单独分析某个方向的棋形
- `analyze_point_patterns(int row, int col, int color, PatternStat *out);`      // 某个点的棋形
  
### 功能函数
- `extract_line()` 提取一行
- `match_pattern()` 匹配



## 待做：

- minimax部分

- 算杀部分



