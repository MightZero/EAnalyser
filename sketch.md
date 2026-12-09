### Definitions

1. Token

    token 定义为单个小写英文单词，在给定的文本中由空格、换行符、标点符号等字符分隔。

2. Top-K

    为便于后向预测，每个词存储自身对其后续和前序 M 个词的概率贡献向量。
    
    预测时前序词汇的权重等比下降，给出最可能出现的 Top-K 词汇

3. 词表

    词表定义为包含若干 Token 及其统计信息的数据库。

    - 词表在文件中的存在形式

        将词表按照字典序排序并顺序存储到数据库文件 `database.bin`

        数据库头部包含数据库的全局参数：

        |字段|数据类型|字节数|说明|
        |:-:|:-:|:-:|:-:|
        |Magic|`uint32`|4|数据库魔数|
        |N|`uint32`|4|数据库 Token 总数|
        |M|`uint32`|4|统计的滑动窗口半径|
        |K|`uint32`|4|统计 Top-K 的参数 K|

        词表的 token 条目按照以下顺序排列

        |字段|数据类型|字节数|说明|
        |:-:|:-:|:-:|:-:|
        |ID|`uint32`|4|Token 在数据库中的编号|
        |TotalCount|`uint32`|4|Token 在所有文件中的出现次数|
        |FileCount|`uint32`|4|包含 Token 的文件数量|
        |Length|`uint32`|4|Token 字符串的长度|
        |String|`char[]`|1*Length|Token 字符串的原始值|
        |pTopKID|`uint32[]`|4*K|前向 Top-K 统计 Token 的 ID|
        |pTopKP|`uint32[]`|4*K|前向 Top-K 统计 Token 对应的出现次数|
        |rTopKID|`uint32[]`|4*K|后向 Top-K 统计 Token 的 ID|
        |rTopKP|`uint32[]`|4*K|后向 Top-K 统计 Token 对应的出现次数|

        String 字段的长度对齐到 4 的整数倍。

    - 词表在内存中的存在形式

        单个 Token 以 `class Token` 存储，其参数与文件形式基本相同。
        
        使用 `std::vector<Token>` 按照与文件形式相同的顺序存储 Tokens
    
        使用 `std::unordered_map<std::string,uint32>` 存储 String $\to$ ID 的映射

4. 配置文件
    - `data/.config`

        |字段|数据类型|字节数|说明|
        |:-:|:-:|:-:|:-:|
        |M|`uint32`|4|统计的滑动窗口半径|
        |K|`uint32`|4|统计 Top-K 的参数 K|

    - `data/.ignore`

        一行一个存储停用词

### Modules

| 模块文件 | 职责 |
|---|---|
| `IO.hpp` | 文件 I/O。提供文件的字节读取接口和 `create_if_missing` 接口。 |
| `database.hpp` | 定义 `Token` 和内存词表，维护按字典序排列的记录与字符串到 ID 的索引，提供词频、文件数和 Top-K 数据的查询。负责按上文格式校验、解析和序列化 `database.bin` 的字节。 |
| `statistic.hpp` | 从语料构建词表。负责分词与停用词处理、词汇去重排序、统计总出现次数和包含文件数，以及按文件计算滑动窗口 Top-K 数据。预测时使用已有词表，按前序词距离等比衰减后合并候选分数。 |
| `terminal.hpp` | 封装 Windows 和 POSIX 的终端模式。构造 `Terminal` 时设置逐键输入所需的模式，析构时恢复原设置。 |
| `TUI.hpp` | 管理类 Vim 的交互模式、按键处理、输入缓冲区、命令解析和界面绘制。Insert 模式调用统计模块取得预测结果，并显示在底栏。统计查询通过词表接口完成。 |
| `main.cpp` | 程序入口。确定语料、配置和数据库路径，创建缺失的默认配置，解析 `data/.config` 和 `data/.ignore`，协调数据库加载、手动重建和 TUI 启动。 |

`main.cpp` 调用 I/O 模块读写实际文件，并在数据库模块与 I/O 模块之间传递原始字节。统计模块接收语料内容、配置和停用词，返回构建好的词表。TUI 使用词表和预测接口。

### `main` 的调用顺序

1. 确定路径和本次操作，准备 `data/` 目录，用 `create_if_missing` 创建缺失的配置文件。
2. 普通启动时，通过 `FILE_IO::read` 读取 `database.bin`，交给数据库模块校验和解析。数据库缺失或解析失败时，提示用户手动重建。
3. 用户主动发起重建时，读取并解析 `data/.config` 和 `data/.ignore`，枚举 `texts/` 中参与统计的文件，并逐个读取原始内容。统计模块构建词表，数据库模块序列化词表，再由 `FILE_IO::write` 保存。语料或配置变更由用户决定何时重建。
4. 词表就绪且需要进入交互时，构造 `Terminal` 并启动 TUI。退出交互后，`Terminal` 随作用域结束而恢复终端设置。


### 信息流向
    数据库构建的信息流： text.txt -> IO -> STATSITIC -> DATABASE -> IO -> database.bin

    数据库读取的信息流： database.bin -> IO -> DATABASE

    TUI读取词汇统计的信息流： input -> TUI -> DATABASE -> TUI -> output

    TUI预测词汇的信息流：input -> TUI -> (DATABASE -> ) STATISTIC -> TUI -> output

### TUI示例

- 主页面
    ```
    ~
    ~  Welcome to EAnalyser
    ~  - <I> Input mode 
    ~  - <:> Command mode
    ~        :query <word> Query statistics
    ~  - <ESC> Cancel/Exit
    ~
    >
    ```
- 输入模式/词汇预测
    ```
    ~ I want to _
    ~
    ~
    ~
    ~
    ~
    - INSERT - 1. learn 2. see 3. look
    ```
- 词汇查询
    ```
    ~ Large
    ~ Total Count: 17
    ~ File Count: 4
    ~ Top-K Words:
    ~ 1. *extreme:5, 2. case*:2
    ~
    > :query large
    ```