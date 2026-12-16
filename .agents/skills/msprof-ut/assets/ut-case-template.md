# UT 用例质量自检与模板

> 用例质量要求见 [../SKILL.md](../SKILL.md) 的“用例质量要求”。本模板只提供用例自检和写法示例，不替代仓库既有测试风格。

## 1. 用例元信息

| 项 | 内容 |
| --- | --- |
| 被测单元 |  |
| 场景 |  |
| 预期 |  |
| 用例名 |  |
| 文件/目录 |  |
| 关联 Issue/PR |  |

## 2. 六项自检

| 维度 | 要求 | 自检结果 / 证据 |
| --- | --- | --- |
| a 有效性 | 断言能真正失败；不是空断言、print、只验证不抛异常、非空类弱断言、抄实现输出做期望值、mock 被测对象、sleep 等待、共享可变状态 |  |
| b 可诊断性 | 用例名含“单元 + 场景 + 预期”；断言信息含期望与实际；输入构造一眼可见 |  |
| c 契约性 | 只断言公开输出与协议边界（DB/HTTP/MQ 等）的 mock 调用；无私有状态断言、域内 mock 断言；参数化；单用例单行为 |  |
| d 负贡献 | 删除冗余用例、修复 flaky 或缩短套件（没有则说明无） |  |
| e 极简性 | 无 mock，或 mock 外部依赖 < 50%；不读 mock 配置也能懂用例 |  |
| f 确定性 | 新增用例通过乱序 + 重复执行验证，并给出 CI 记录或本地命令结果 |  |

提交前优先保证 a 有效性，再补齐 b、c，并尽量满足 d/e/f。

## 3. 命名示例

```text
# 示例 1：充分自解释的用例名
test_executeDownload_given_absFilePath_when_fileNotExist_then_throwException()

# 示例 2：简短注释 + 用例名
# 文件不存在，执行下载操作应该抛出异常
test_executeDownload_ifFileNotExist()
```

无论采用哪种风格，读用例名应能看出“单元 + 场景 + 预期”。

## 4. 用例骨架

Python：

```python
# 文件不存在，执行下载操作应该抛出异常
def test_executeDownload_ifFileNotExist(self):
    # 输入构造（一眼可见）
    path = "/tmp/not_exists"

    with self.assertRaises(FileNotFoundError) as ctx:
        execute_download(path)

    self.assertIn("not exist", str(ctx.exception))
```

C++（GoogleTest，命名风格按仓库相邻用例调整）：

```cpp
TEST(DownloadTest, ExecuteDownload_FileNotExist_ThrowException)
{
    const std::string path = "/tmp/not_exists";

    EXPECT_THROW(ExecuteDownload(path), std::runtime_error);
}
```

## 5. 禁止清单

- 空断言、只 print、只断言“不抛异常”、非空类弱断言。
- 抄实现输出做期望值；mock 被测对象。
- `sleep` 等待；共享可变状态导致顺序依赖。
- 私有状态断言、域内 mock 断言。
- 复制粘贴用例（应参数化）；单用例多行为。
- 为了通过而删用例、放宽断言、跳过检查。

## 6. 确定性验证记录

- 乱序执行命令与结果：
- 重复执行命令与结果：
- CI 记录链接或运行编号：
- 未执行时说明环境原因（不得写成已验证）：
