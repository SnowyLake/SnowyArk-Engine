# 模型加载

## 目录

- [当前范围](#当前范围)
- [CPU 网格与导入规则](#cpu-网格与导入规则)
- [GPU 上传与绘制](#gpu-上传与绘制)
- [资产与许可](#资产与许可)
- [验证](#验证)

## 当前范围

本阶段对应 Vulkan 教程的 [Loading models](https://docs.vulkan.org/tutorial/latest/08_Loading_models.html). `Runtime/Mesh` 将 OBJ 转换为引擎的 CPU 顶点和 UInt32 索引, `RenderPipeline` 负责通过现有 GAL 上传并绘制. GAL 已支持这些缓冲和索引类型, 本阶段没有新增后端接口.

目前只渲染一份合并后的三角形网格, 显式绑定一张纹理, 使用已有 MVP 和深度测试. 不读取 MTL 材质, 不保存法线, 不实现光照, submesh, 场景层级或资产缓存. 解析使用 vcpkg 固定基线提供的 tinyobjloader, 以 Runtime 私有静态依赖链接, 第三方类型不出现在公开头文件中.

## CPU 网格与导入规则

`MeshData::LoadObj(const std::filesystem::path&)` 返回拥有数据的值对象, 包含 `vertices` 和 `indices`. `MeshVertex` 使用 `glm::vec3` 保存位置和颜色, 使用 `glm::vec2` 保存 UV, 布局为 32 字节, 字段偏移为 0, 12, 24. 默认位置和 UV 为零, 颜色为白色. 顶点直接按对象字节上传, 不做格式转换; 类型旁的编译期检查约束总大小, 字段顺序和紧密排列由 CPU 字节回归验证. `MeshData` 不依赖 GAL, Vulkan 或 RenderPipeline.

文件通过原生路径的 `ifstream` 读取, 再交给 `ObjReader::ParseFromString`, 支持 Windows Unicode 路径. 输入文件必须非空且不超过 `INT_MAX` 字节. 字符串解析只使用提供的内容, 不沿 `mtllib` 路径打开外部文件. 解析失败抛出异常; tinyobjloader 的非致命警告会写入日志, 包括材质未导入等情况.

导入规则如下:

| 数据 | 处理 |
| --- | --- |
| 多个 object / group / shape | 按解析顺序合并所有 mesh 面, 保留面 winding |
| 多边形 | 使用 tinyobjloader 内置三角化, 消费结果时确认每个面有三个角 |
| 位置 | 保留坐标和尺寸, 不自动居中, 缩放或改变坐标系 |
| UV | 每个三角形角必须有合法 UV 索引, 转换为 `(u, 1 - v)`, 不钳制范围 |
| 顶点颜色 | 固定白色, 保持纹理本色 |
| 法线, 平滑组和材质 | 当前不消费, 不纳入顶点身份 |
| 点和线 | 不参与三角形绘制; 若最终无三角形则报错 |

UV 翻转只发生在导入边界, 与 `ImageData` 的顶部首行像素约定对应, Shader 不再翻转. 缺失 UV 的模型会明确失败, 不用默认坐标掩盖纹理资源问题. 当前三角化适用于教程模型和常规简单面, 不承诺修复自交或退化多边形; 解析器可能警告并跳过无法处理的面, 有剩余合法三角形时仍可加载.

消费前验证位置和 UV 索引范围及最终浮点值的有限性, 并限制输出数量在 UInt32 绘制范围与容器容量内. 去重按完整输出顶点精确相等判定, 不做 epsilon 焊接. 哈希使用标准浮点哈希组合位置和 UV, 颜色恒为白色. 这样既能合并不同源索引下的相同值, 又保留同位置不同 UV 的接缝, 也不会把正负零误判成不同 key. 输出顶点按首次使用顺序生成, 不依赖哈希表遍历顺序.

## GPU 上传与绘制

`RenderPipeline::Initialize` 加载 `Models/VikingRoom.obj` 和 `Textures/VikingRoom.png`, 将 `MeshData` 的顶点和索引字节交给现有 `CreateBuffer`. 同步上传成功后 CPU 数据即可释放; pass 只保存 GPU 缓冲和 `m_IndexCount`. 所有资源先在局部创建, 完整成功后才写入成员, 初始化失败仍沿用应用清理路径.

录制时绑定 UInt32 索引缓冲并按运行时数量调用 `DrawIndexed`. 每帧不解析模型, 不上传几何, 不新增几何分配或 GPU 等待. `Shutdown` 在 GPU 完成后释放资源并清零索引数量. MVP, 每帧槽 Uniform 和深度图的所有权保持原有约定, 见 [Uniform 缓冲](UniformBuffers.md) 与 [深度缓冲](DepthBuffering.md).

现有 Shader 保持位置 / 颜色 / UV 输入并输出纹理采样值乘以白色顶点色. 没有为本章加入新材质描述或光照字段. 后续真正需要这些属性时再扩展网格格式和 Shader 契约.

## 资产与许可

示例采用 nigelgoh 的 Viking room, 下载自 Vulkan 官方教程的 [OBJ](https://docs.vulkan.org/tutorial/latest/_attachments/assets/viking_room.obj) 和 [纹理](https://docs.vulkan.org/tutorial/latest/_attachments/assets/viking_room.png). 教程版本调整了原模型的尺寸和方向; 本仓库只按项目约定重命名文件, 未修改资产内容.

模型和配套纹理采用 CC BY 4.0, 独立于引擎代码的 MIT 许可. 作者, 原始作品, 下载来源, 许可证和修改说明记录在 [VikingRoom.LICENSE.txt](../../Assets/Models/VikingRoom.LICENSE.txt). Editor 与 Tests 的资产目标用 `copy_if_different` 部署模型, 纹理和许可说明, 资产内容变化不要求重新链接程序. `Checker.png` 继续用于图像和采样回归.

## 验证

CPU 测试逐字节检查 GLM 顶点与 32 字节位置 / 颜色 / UV 格式一致, 检查默认字段值, 三角形顺序, 白色顶点色, V 翻转, 跨 shape / 源索引的值去重, 正负零, UV 接缝和超范围 UV, 四边形三角化的面积与 winding, 负索引, Unicode 路径, 忽略 MTL 和点线. 错误用例覆盖缺失 / 空 / 无几何文件, 缺失 UV, 越界或非法索引, 以及非有限输出属性.

合成用例生成 65,538 个唯一顶点, 验证索引值超过 UInt16 范围后仍保留. 部署的 Viking room 本身也参与 CPU 加载, 去重和索引范围检查, 不把它当作大索引范围的验证依据.

GPU 回归经过实际示例初始化和绘制, 在模型与测试三角形间交替, 测试三角形也直接上传 `MeshVertex` 数据, 保留 UInt16 / UInt32 索引覆盖及已有深度遮挡查询, 窗口尺寸变化, 零尺寸恢复和重新初始化检查. 测试不比对最终图像像素, 模型纹理朝向和完整画面仍需目视验收. 运行命令见 [编译与测试](../Building.md#编译与测试).
