// 预定义的性能事件列表 - 通过包含外部文件定义

CPU_EVENT(frameRead)         // 读取视频帧
CPU_EVENT(bitstreamWrite)    // 写入比特流
CPU_EVENT(frameThread)       // 帧级线程处理
CPU_EVENT(encodeCTU)         // 编码CTU（编码树单元）
CPU_EVENT(filterCTURow)      // 滤波CTU行
CPU_EVENT(slicetypeDecideEV) // 切片类型决策
CPU_EVENT(prelookahead)      // 预处理前瞻分析
CPU_EVENT(estCostSingle)     // 单参考帧成本估算
CPU_EVENT(estCostCoop)       // 协作成本估算
CPU_EVENT(pmode)             // 预测模式选择
CPU_EVENT(pme)               // 运动估计预处理