# Lambda-BF Language Specification

## 1. 设计哲学与核心边界

$\lambda_{\text{BF}}$ 是一门以纯无类型（Untyped）Call-by-Value（CBV）$\lambda$ 演算结合 7 个 Brainfuck（BF）纸带原语为核心的极简函数式语言。

* **极致纯粹**：无类型系统、无语义定义、语法极简、无字节码虚拟机、无复杂过程宏系统。
* **职责正交**：元层指令（文件导入与条件编译）100% 隔离在 `Preprocessor` 中；语言层宏替换、语法糖与编译期纯项折叠 100% 在 `Elaborator` 结束前完成；核心求值器与所有后端仅面对闭合核心项 $\text{Term}(0)$（原语使用独立的 $\text{prim}(p)$ 构造子表示，顶层不含任何自由变量）。
* **单一求值根**：程序由非空的顶层定义列表构成，**主文件展开后的最后一条定义**经 `Elaborator` 处理后的 $\text{Term}(0)$ 自动作为唯一的求值树。

---

## 2. 编译与执行流水线

$$
\text{Source Files}
\xrightarrow{\text{Preprocessor}} \text{Expanded Text}
\xrightarrow{\text{Lexer}} \text{Tokens}
\xrightarrow{\text{Parser}} \text{AST (Defs)}
\xrightarrow{\text{Elaborator}} \text{Term}(0)
\xrightarrow{\text{Evaluator (CEK) / Compiler (Codegen)}} \text{Tape} \times \text{IO}
$$

* **`Preprocessor`**：处理 `:load` 路径去重防环导入与 `:if` / `:else` / `:end` 布尔集合条件过滤，输出展开后的源码文本。
* **`Lexer`**：将展开后的源码文本切分为 Token 序列。
* **`Parser`**：将 Token 序列解析为带变量名的表层顶层定义 AST（`Defs`，即 `{ name: string; expr: Expr }`），并在构造 `Def` 时直接将参数列表柯里化折入右值表达式（`name p1 ... pk = body` $\Rightarrow$ `name = \p1 ... pk. body`）。
* **`Elaborator`**：按源码顺序（先定义后使用）自上而下处理每条顶层定义，维护只存放闭合项的净定义表 $M : \text{Ident} \rightharpoonup \text{Term}(0)$。每条定义执行以下步骤：
  1. **Intrinsic 特化（可选）**：在顶层定义录入阶段匹配固定标准库定义名与期望 RHS AST 结构；命中则直接将该条目记为内部隐藏原语节点 `prim(p)` 存入 $M$，跳过后续两步（详见第 9 节）。
  2. **定义展开与 De Bruijn 转换**：单遍递归翻译 `SurfaceExpr -> Term`，同时完成局部 $\lambda$ 遮蔽判定、内置原语解析（`E-Prim`）、顶层 `def` 引用替换（直接插入 $M(x) \in \text{Term}(0)$，无混合 AST、无需移位）与 De Bruijn 索引化。
  3. **`foldPure`（可选）**：对刚转换完的当前定义项 $t \in \text{Term}(0)$ 执行极大纯闭子项折叠（$G \in \mathbb{N}$ 为静态折叠步数上限，满足 $\text{isPure}(t) = \text{closedAt}(0, t) \land \text{noPrim}(t)$ 时直接求值，否则递归检查内部子项）。

**优化范围**（可选启用，均为保语义变换；`--no-opt` 跳过）：

1. **特化（Intrinsic 特化）**：前端优化，在顶层 `def` 录入阶段将已有等价纯 $\lambda$ 实现的标准库固定定义替换为内部隐藏原语（第 9 节）。
2. **编译期计算（`foldPure`）**：中端优化，在核心项 $\text{Term}(0)$ 上对满足 $\text{isPure}(t)$ 的极大纯闭子项执行编译期 CBV 求值折叠（第 7 节）。

* **Evaluator (CEK) & Compiler (Codegen)：**
  1. **Idris 2**：形式化规范、带索引语法树 `Term n` 与语义保持证明。
  2. **C CEK Interpreter**：堆上延续帧 `Cont` 与 Arena 内存池管理，差分测试 Oracle。
  3. **JavaScript**：Trampoline 调度防爆栈。
  4. **Lua**：负下标 `table` 模拟双向无限纸带 + 原生 Proper Tail Calls。
  5. **Chez Scheme / Racket**：原生强制 TCO 直接映射核心语义。
  6. **RefC（久远的可能目标）**：引用计数（RC）C 编译后端，脱离 Arena 只增不减的局限，面向长运行期程序实现确定性内存回收。

---

## 3. Preprocessor 形式化规范

### 3.1 语法 (Surface Meta-Grammar)

```ebnf
Program    ::= Item+
Item       ::= Def
             | ":load" String
             | ":if" "!"? Ident Item* (":else" Item*)? ":end"
```

* 字符串采用双引号 `"..."`，避免与 BF 原语 `<`、`>` 冲突。
* 指令仅允许出现在顶层，禁止嵌入表达式内部。

### 3.2 归约规则

预处理器状态转移写作 $\langle \text{Items},\; p,\; \mathcal{L} \rangle \Downarrow_{\text{pp}}^{\Phi} \langle \Delta,\; \mathcal{L}' \rangle$，其中：

* $\text{Items}$ 为待处理的顶层项序列，$\varepsilon$ 表示空序列，$x \cdot R$ 表示首项 $x$ 拼上剩余序列 $R$；
* $p$ 为当前源文件所在目录路径；
* $\mathcal{L}$ 为已加载文件的规范路径集合（防循环包含，初始化为包含主文件规范路径的集合），处理完更新为 $\mathcal{L}'$；
* $\Phi$ 为命令行传入的编译期布尔标志集合（如 `-DDEBUG` 中的 `DEBUG`）；
* $\Delta$ 为输出的扁平顶层定义列表，$\mathbin{\Vert}$ 表示列表拼接。

$$
\frac{}{\langle \varepsilon,\; p,\; \mathcal{L} \rangle \Downarrow_{\text{pp}}^{\Phi} \langle \varepsilon,\; \mathcal{L} \rangle} \;(\text{PP-Empty})
$$

$$
\frac{\langle R,\; p,\; \mathcal{L} \rangle \Downarrow_{\text{pp}}^{\Phi} \langle \Delta,\; \mathcal{L}' \rangle}{\langle D \cdot R,\; p,\; \mathcal{L} \rangle \Downarrow_{\text{pp}}^{\Phi} \langle D \cdot \Delta,\; \mathcal{L}' \rangle} \;(\text{PP-Def})
$$

*(规则 `PP-Load-*` 中，$s$ 为 `:load` 后的字符串路径，$q = \text{canon}(p, s)$ 为相对于目录 $p$ 解析并规范化后的绝对路径；$\text{dir}(q)$ 取文件 $q$ 所在目录，$\text{parse}(q)$ 读取并解析文件 $q$ 的顶层项。)*

$$
\frac{q = \text{canon}(p, s) \qquad q \in \mathcal{L} \qquad \langle R,\; p,\; \mathcal{L} \rangle \Downarrow_{\text{pp}}^{\Phi} \langle \Delta,\; \mathcal{L}' \rangle}{\langle (\text{:load } s) \cdot R,\; p,\; \mathcal{L} \rangle \Downarrow_{\text{pp}}^{\Phi} \langle \Delta,\; \mathcal{L}' \rangle} \;(\text{PP-Load-Skip})
$$

$$
\frac{q = \text{canon}(p, s) \qquad q \notin \mathcal{L} \qquad \langle \text{parse}(q),\; \text{dir}(q),\; \mathcal{L} \cup \{q\} \rangle \Downarrow_{\text{pp}}^{\Phi} \langle \Delta_1,\; \mathcal{L}_1 \rangle \qquad \langle R,\; p,\; \mathcal{L}_1 \rangle \Downarrow_{\text{pp}}^{\Phi} \langle \Delta_2,\; \mathcal{L}_2 \rangle}{\langle (\text{:load } s) \cdot R,\; p,\; \mathcal{L} \rangle \Downarrow_{\text{pp}}^{\Phi} \langle \Delta_1 \mathbin{\Vert} \Delta_2,\; \mathcal{L}_2 \rangle} \;(\text{PP-Load-Exec})
$$

*(规则 `PP-If-*` 中，$c$ 为条件项 `F` 或 `!F`，$T$ 为条件成立时的分支体，$E$ 为 `:else` 分支体（省略 `:else` 时视为 $E = \varepsilon$）。判定函数 $\text{sat}(\Phi, F) \iff F \in \Phi$，$\text{sat}(\Phi, !F) \iff F \notin \Phi$。)*

$$
\frac{\text{sat}(\Phi, c) \qquad \langle T,\; p,\; \mathcal{L} \rangle \Downarrow_{\text{pp}}^{\Phi} \langle \Delta_1,\; \mathcal{L}_1 \rangle \qquad \langle R,\; p,\; \mathcal{L}_1 \rangle \Downarrow_{\text{pp}}^{\Phi} \langle \Delta_2,\; \mathcal{L}_2 \rangle}{\langle (\text{:if } c \; T \; \{:else \; E\;\}) \cdot R,\; p,\; \mathcal{L} \rangle \Downarrow_{\text{pp}}^{\Phi} \langle \Delta_1 \mathbin{\Vert} \Delta_2,\; \mathcal{L}_2 \rangle} \;(\text{PP-If-True})
$$

$$
\frac{\neg \text{sat}(\Phi, c) \qquad \langle E,\; p,\; \mathcal{L} \rangle \Downarrow_{\text{pp}}^{\Phi} \langle \Delta_1,\; \mathcal{L}_1 \rangle \qquad \langle R,\; p,\; \mathcal{L}_1 \rangle \Downarrow_{\text{pp}}^{\Phi} \langle \Delta_2,\; \mathcal{L}_2 \rangle}{\langle (\text{:if } c \; T \; \{:else \; E\;\}) \cdot R,\; p,\; \mathcal{L} \rangle \Downarrow_{\text{pp}}^{\Phi} \langle \Delta_1 \mathbin{\Vert} \Delta_2,\; \mathcal{L}_2 \rangle} \;(\text{PP-If-False})
$$

* **非空顶层输出约束**：单个被 `:load` 的子文件或 `:if` 分支允许展开为空（$\Delta_1 = \varepsilon$）；但**主文件彻底展开后**若最终输出 $\Delta = \varepsilon$（无任何顶层定义可用作求值根），预处理器必须直接报编译错误。

---

## 4. 表层语法 (Surface Syntax)

```ebnf
Def      ::= Ident Ident* "=" Expr        (* 含 Name = Expr、Name p = Body、_ = Expr *)

Expr     ::= Atom+                        (* 左结合函数应用 *)

Atom     ::= Ident
           | Prim                         (* + | - | > | < | . | , | ? *)
           | "\" Ident "." Expr
           | "(" Expr ")"
```

* 定义级柯里化折入在 `Parser` 阶段完成：

  $$
  \text{Name } p_1 \dots p_k = \text{Body} \xrightarrow{\text{Parser}} \text{Name} = \lambda p_1 \dots p_k.\, \text{Body}
  $$

---

## 5. 核心语法与 De Bruijn 索引 (`Term n`)

核心 AST 包含 4 个构造子，自然数 $n \in \mathbb{N}$ 静态约束允许出现的自由变量索引上界（在 Idris 2 中写作 `Term : Nat -> Type`）：

$$
t \in \text{Term}(n) ::= \text{var}(k) \quad (0 \le k < n)
\mid \text{prim}(p) \quad (p \in \text{Prim})
\mid \lambda.\, t \quad (t \in \text{Term}(n+1))
\mid t_1 \, t_2 \quad (t_1, t_2 \in \text{Term}(n))
$$

### 5.1 内置原语集合 (`Prim`)

原语独立于 De Bruijn 变量索引体系之外，构成一个有限符号集合，不占用任何变量槽位，也不规定或依赖任何整数编号。表层语法中 7 个 BF 基础原语均为不能作为 `Ident` 的特殊符号，与标识符命名空间在词法层彻底不相交：

$$
\text{Prim} = \{ \text{INC},\; \text{DEC},\; \text{RIGHT},\; \text{LEFT},\; \text{OUT},\; \text{IN},\; \text{ISZ} \}
$$

| 符号 | 原语构造子 | 语义作用 |
| :---: | :--- | :--- |
| `+` | `INC` | 当前纸带单元 $+1$，返回 `unit` |
| `-` | `DEC` | 当前纸带单元 $-1$，返回 `unit` |
| `>` | `RIGHT` | 纸带指针 $+1$，返回 `unit` |
| `<` | `LEFT` | 纸带指针 $-1$，返回 `unit` |
| `.` | `OUT` | 输出当前单元值，返回 `unit` |
| `,` | `IN` | 读入字节并写入当前单元（EOF 时纸带不变），返回 `unit` |
| `?` | `ISZ` | 测试当前单元是否为 $0$，返回 Church 布尔值 `true` / `false` |

*(注：内部 IR 还可包含由第 9 节 Intrinsic 特化生成的隐藏原语 `IntrinsicPeek` / `IntrinsicClear`，对用户源码不可见。)*

---

## 6. Elaborator 形式化翻译规则

### 6.1 单遍展开与 De Bruijn 转换 (`SurfaceExpr -> Term`)

设：

* $\Gamma = [x_0, x_1, \dots, x_{d-1}]$ 为局部 $\lambda$ 参数名栈（栈顶 $x_0$ 对应索引 `0`，栈长 $|\Gamma| = d$）；
* $M : \text{Ident} \rightharpoonup \text{Term}(0)$ 为顶层单遍净定义表（仅存放已闭合的 `Term(0)`，含普通展开项与特化后的 `prim(p)` 节点）；
* $\Gamma; M \vdash e \leadsto t$ 表示**单遍递归翻译**表层表达式 $e$ 为纯核心项 $t \in \text{Term}(|\Gamma|)$。

输入类型（表层 `SurfaceExpr`）与输出类型（核心 `Term`）严格分离，查表命中的 $M(x) \in \text{Term}(0)$ 直接返回到输出树，**不存在既有 De Bruijn 索引又有 `Ident` 的混合 AST**。

$$
\frac{x_k \in \Gamma \quad (k \text{ 为最小索引})}{\Gamma; M \vdash x_k \leadsto \text{var}(k)} \;(\text{E-Local})
$$

$$
\frac{x \notin \Gamma \qquad x \in \text{dom}(M)}{\Gamma; M \vdash x \leadsto M(x)} \;(\text{E-Macro})
$$

*(因 $M(x) \in \text{Term}(0)$ 不含任何自由变量，插入任意 $\lambda$ 嵌套深度均无需 De Bruijn 移位，也不会被调用点的局部 $\lambda$ 捕获。局部 $\lambda$ 遮蔽判定仍由 `E-Local` 优先拦截：即使 $x$ 已被特化为 `prim(p)`，`\x. x` 中的 `x` 依然翻译为 `var(0)`。若 $x \notin \Gamma$ 且 $x \notin \text{dom}(M)$，则属于未定义标识符，直接报编译错误。)*

$$
\frac{p \in \text{Prim}}{\Gamma; M \vdash \text{prim}_p \leadsto \text{prim}(p)} \;(\text{E-Prim})
$$

*(表层 `prim` 为不能作为 `Ident` 的特殊符号，语法上不可能被局部 $\lambda$ 绑定，因此 `E-Prim` 无需查询 $\Gamma$。)*

$$
\frac{(x \cdot \Gamma); M \vdash e \leadsto t}{\Gamma; M \vdash (\lambda x.\, e) \leadsto \lambda.\, t} \;(\text{E-Lam})
$$

$$
\frac{\Gamma; M \vdash e_1 \leadsto t_1 \qquad \Gamma; M \vdash e_2 \leadsto t_2}{\Gamma; M \vdash (e_1 \, e_2) \leadsto t_1 \, t_2} \;(\text{E-App})
$$

### 6.2 顶层单遍顺序录入与唯一求值根

对于 `Parser` 输出的非空定义列表 $[x_1 = e_1,\; \dots,\; x_n = e_n]$（$n \ge 1$），采用先定义后使用的单遍顺序处理，初始净定义表 $M_0 = \emptyset$。处理第 $i$ 条定义时：

1. **命中特化（可选）**：

   $$
   \frac{\text{matchStdIntrinsic}(x_i, e_i) = p \qquad M_i = M_{i-1}[x_i \mapsto \text{prim}(p)]}{M_{i-1} \vdash (x_i, e_i) \Rightarrow M_i,\; \text{prim}(p)}
   $$

2. **定义展开与 `foldPure`（可选）**：

   $$
   \frac{\varepsilon; M_{i-1} \vdash e_i \leadsto t_i \qquad t_i' = \text{foldPure}(G, t_i) \qquad M_i = M_{i-1}[x_i \mapsto t_i']}{M_{i-1} \vdash (x_i, e_i) \Rightarrow M_i, \; t_i'}
   $$

3. **仅定义展开（`--no-opt`）**：

   $$
   \frac{\varepsilon; M_{i-1} \vdash e_i \leadsto t_i \qquad M_i = M_{i-1}[x_i \mapsto t_i]}{M_{i-1} \vdash (x_i, e_i) \Rightarrow M_i, \; t_i}
   $$

* 因净定义表 $M_i$ 仅保存已转换且已折叠的 `Term(0)`，后续定义引用 $x_i$ 时无需重复遍历、无需重新转索引，也无需重复执行 `foldPure`。
* 若后续存在同名定义覆盖，先前已录入 $M$ 的定义保存的是定义当时的 `Term(0)` 值，不受后续覆盖影响。
* 全部定义处理完后，净定义表 $M_n$ 立即丢弃。
* **唯一求值根**为 $t_n' \in \text{Term}(0)$（或 `--no-opt` 下的 $t_n \in \text{Term}(0)$，即主文件展开后的最后一条定义）。

---

## 7. 静态纯折叠 (`foldPure`) 与纯度判定

### 7.1 闭合性辅助谓词与纯度定义

定义作用域闭合谓词 $\text{closedAt}(d, t)$，表示子项 $t$ 的所有自由变量索引均严格小于绑定深度 $d$：

$$
\text{closedAt}(d, \text{var}(k)) = (k < d) \qquad
\text{closedAt}(d, \text{prim}(p)) = \text{true}
$$

$$
\text{closedAt}(d, \lambda.\, b) = \text{closedAt}(d + 1, b) \qquad
\text{closedAt}(d, t_1 \, t_2) = \text{closedAt}(d, t_1) \land \text{closedAt}(d, t_2)
$$

定义无原语谓词 $\text{noPrim}(t)$，表示子项 $t$ 中不含任何内置原语（包括 7 个基础 BF 原语以及内部隐藏的 `IntrinsicPeek` / `IntrinsicClear`）：

$$
\text{noPrim}(\text{var}(k)) = \text{true} \qquad
\text{noPrim}(\text{prim}(p)) = \text{false}
$$

$$
\text{noPrim}(\lambda.\, b) = \text{noPrim}(b) \qquad
\text{noPrim}(t_1 \, t_2) = \text{noPrim}(t_1) \land \text{noPrim}(t_2)
$$

对外暴露纯度判定：

$$
\text{isPure}(t) = \text{closedAt}(0, t) \land \text{noPrim}(t)
$$

*(注：因原语独立于 De Bruijn 索引之外，顶层定义几乎都是闭合的；必须同时满足 $\text{closedAt}(0, t)$（无悬空自由变量）与 $\text{noPrim}(t)$（无副作用原语），才能保证 $\text{eval\_cbv}_G(t)$ 无需运行时环境且结果放回原处无需移位。工程实现可在 AST 节点上维护 `closed` 与 `noPrim` 缓存位，使每次判定时间为 $O(1)$。)*

### 7.2 极大纯闭子项下探规则

定义带步数上限（Gas）$G \in \mathbb{N}$ 的静态归约函数 $\text{foldPure}(G, t)$：

$$
\text{foldPure}(G, t) =
\begin{cases}
\text{eval\_cbv}_G(t) & \text{if } \text{isPure}(t) \\
\text{var}(k) & \text{if } \neg \text{isPure}(t) \land t = \text{var}(k) \\
\text{prim}(p) & \text{if } \neg \text{isPure}(t) \land t = \text{prim}(p) \\
\lambda.\, \text{foldPure}(G, b) & \text{if } \neg \text{isPure}(t) \land t = \lambda.\, b \\
\text{foldPure}(G, t_1) \, \text{foldPure}(G, t_2) & \text{if } \neg \text{isPure}(t) \land t = t_1 \, t_2
\end{cases}
$$

* **安全不变量**：$\neg \text{isPure}(t)$ 时绝不对 $t$ 触发 $\beta$-归约，仅递归处理内部子项，保证 BF 原语的副作用顺序与执行次数严格不变。
* **熔断保护**：$\text{eval\_cbv}_G(t)$ 在 $G$ 步内未达正规形时安全回退至原项 $t$，防止纯项（如 `pow c10 c10`）在编译期耗尽内存。
* **测试开关**：`--no-opt` 跳过 `foldPure` 与特化，供差分测试。

---

## 8. 动态操作语义 (CEK 抽象机)

### 8.1 语义域

* **值 $v$**：$v ::= \langle \lambda.\, t,\; \rho \rangle \mid \text{Prim}(p)$（闭包或原语值）。
* **环境 $\rho$**：$\rho ::= \varepsilon \mid v \cdot \rho$，初始环境 $\rho_0 = \varepsilon$，$\rho[k]$ 取第 $k$ 个元素。
* **延续 $\kappa$**：$\kappa ::= \text{mt} \mid \text{ar}(t,\; \rho,\; \kappa) \mid \text{fn}(v,\; \kappa)$（空栈 / 等待函数求值完再求值实参 $t$ / 函数值 $v$ 已就绪等待实参）。
* **机器状态 $\sigma$**：$\sigma = (T,\; \text{pos},\; I,\; O)$，其中 $T : \mathbb{Z} \to \mathbb{Z}_N$ 为双向无限纸带（默认模 $N = 256$），$\text{pos} \in \mathbb{Z}$ 为读写头位置，$I$ 为输入字节流，$O$ 为输出字节流。

### 8.2 CEK 核心转移规则

全局配置分为求值态 $\langle t \mid \rho \mid \kappa \mid \sigma \rangle$ 与返值态 $\langle v \mid \kappa \mid \sigma \rangle$：

| 规则名 | 转移前配置 | 转移后配置 |
| :--- | :--- | :--- |
| **CEK-Var** | $\langle \text{var}(k) \mid \rho \mid \kappa \mid \sigma \rangle$ | $\langle \rho[k] \mid \kappa \mid \sigma \rangle$ |
| **CEK-Prim** | $\langle \text{prim}(p) \mid \rho \mid \kappa \mid \sigma \rangle$ | $\langle \text{Prim}(p) \mid \kappa \mid \sigma \rangle$ |
| **CEK-Lam** | $\langle \lambda.\, t \mid \rho \mid \kappa \mid \sigma \rangle$ | $\langle \langle \lambda.\, t, \rho \rangle \mid \kappa \mid \sigma \rangle$ |
| **CEK-App** | $\langle t_1 \, t_2 \mid \rho \mid \kappa \mid \sigma \rangle$ | $\langle t_1 \mid \rho \mid \text{ar}(t_2, \rho, \kappa) \mid \sigma \rangle$ |
| **CEK-Ar** | $\langle v \mid \text{ar}(t_2, \rho, \kappa) \mid \sigma \rangle$ | $\langle t_2 \mid \rho \mid \text{fn}(v, \kappa) \mid \sigma \rangle$ |
| **CEK-Fn-Clo** | $\langle v \mid \text{fn}(\langle \lambda.\, b, \rho' \rangle, \kappa) \mid \sigma \rangle$ | $\langle b \mid v \cdot \rho' \mid \kappa \mid \sigma \rangle$ |
| **CEK-Fn-Prim** | $\langle v \mid \text{fn}(\text{Prim}(p), \kappa) \mid \sigma \rangle$ | $\langle v' \mid \kappa \mid \sigma' \rangle$ *(由 $\delta(p, v, \sigma) = (v', \sigma')$ 给出)* |
| **CEK-Halt** | $\langle v \mid \text{mt} \mid \sigma \rangle$ | **Halt** $(v, \sigma)$ |

此处 $\delta$-规约指**内置原语作用在参数上的纸带/I/O 状态转移规则**。设 $T[\text{pos} \mapsto c]$ 表示更新纸带位置 $\text{pos}$ 的值为 $c$，`_` 表示忽略传入实参值，输入流首字节记作 $c \cdot I$（空输入流即 EOF 记作 $\varepsilon$），输出流追加字节记作 $O \cdot T(\text{pos})$。定义：

* $\text{unit} = \langle \lambda.\, \text{var}(0), \varepsilon \rangle$
* $\text{true} = \langle \lambda.\, \lambda.\, \text{var}(1), \varepsilon \rangle$
* $\text{false} = \langle \lambda.\, \lambda.\, \text{var}(0), \varepsilon \rangle$

$$
\begin{aligned}
\delta(\text{INC},\; \_,\; (T, \text{pos}, I, O)) &= (\text{unit},\; (T[\text{pos} \mapsto T(\text{pos}) + 1], \text{pos}, I, O)) \\
\delta(\text{DEC},\; \_,\; (T, \text{pos}, I, O)) &= (\text{unit},\; (T[\text{pos} \mapsto T(\text{pos}) - 1], \text{pos}, I, O)) \\
\delta(\text{RIGHT},\; \_,\; (T, \text{pos}, I, O)) &= (\text{unit},\; (T, \text{pos} + 1, I, O)) \\
\delta(\text{LEFT},\; \_,\; (T, \text{pos}, I, O)) &= (\text{unit},\; (T, \text{pos} - 1, I, O)) \\
\delta(\text{OUT},\; \_,\; (T, \text{pos}, I, O)) &= (\text{unit},\; (T, \text{pos}, I, O \cdot T(\text{pos}))) \\
\delta(\text{IN},\; \_,\; (T, \text{pos}, c \cdot I, O)) &= (\text{unit},\; (T[\text{pos} \mapsto c], \text{pos}, I, O)) \\
\delta(\text{IN},\; \_,\; (T, \text{pos}, \varepsilon, O)) &= (\text{unit},\; (T, \text{pos}, \varepsilon, O)) \\
\delta(\text{ISZ},\; \_,\; (T, \text{pos}, I, O)) &= (\text{if } T(\text{pos}) = 0 \text{ then } \text{true} \text{ else } \text{false},\; (T, \text{pos}, I, O))
\end{aligned}
$$

*(注：遇到输入流结束 EOF 即 $I = \varepsilon$ 时，默认保持当前纸带单元 $T(\text{pos})$ 不变，各后端须保持一致。)*

---

## 9. 标准库 Intrinsic 特化（可选）

为在不破坏核心极简 `ISZ` 语义的前提下消除高频纸带读取（`read`）与清零（`clear`）的 $Z$ 组合子循环开销，编译器可在 **`Elaborator` 的顶层定义录入阶段** 对标准库 `:load std` 中的固定定义体执行极简的表项级匹配与替换：

1. **执行位置**：属于 `Elaborator`。

2. **匹配与替换**：直接对顶层定义 $(x_i, e_i)$ 的定义名与期望 RHS AST 做判等；命中则直接向净定义表 $M$ 录入内部隐藏原语节点 `prim(p)`（跳过该条目的 `elab` 与 `foldPure`）。后续所有引用点直接复用 `E-Local` 与 `E-Macro` 的同一套局部 $\lambda$ 遮蔽与查表逻辑，**特化本身不扫表达式内部，也不单独维护局部作用域栈**。

3. **自包含前提**：仅在目标定义期望 RHS 自包含（或其依赖的其他顶层 `def` 也已通过 std 一致性校验）时允许直接替换；不满足时安全回退为常规展开与 De Bruijn 转换。

4. **隐藏原语**：替换后的节点为仅存在于内部 IR 的隐藏单参原语（对用户源码不可见），在 `foldPure` 的 $\text{noPrim}(t)$ 判定中一律视为非纯原语（返回 `false`）。

5. **$\delta$ 语义**：

   $$
   \begin{aligned}
   \delta(\text{IntrinsicPeek},\; \_,\; (T, \text{pos}, I, O)) &= (\text{church}(T(\text{pos})),\; (T, \text{pos}, I, O)) \\
   \delta(\text{IntrinsicClear},\; \_,\; (T, \text{pos}, I, O)) &= (\text{unit},\; (T[\text{pos} \mapsto 0], \text{pos}, I, O))
   \end{aligned}
   $$

   其中 $\text{church}(c)$ 表示对应整数 $c \in \mathbb{Z}_N$ 的 Church 数闭包。

---

## 10. 后端实现不变量与测试策略

1. **尾调用与防爆栈不变量**：所有后端必须保证在深度尾递归（如基于 $Z$ 组合子的 BF 循环翻译）下栈空间为 $O(1)$：
   * **C CEK**：`Cont` 分配在堆上（配合 Arena），主循环为扁平 `while`。
   * **JS**：闭合函数返回包装为 thunk，由外层 `while (typeof v === 'function')` Trampoline 驱动。
   * **Lua**：利用原生 Proper Tail Calls；纸带直接映射到支持负整数键的 `table`。
   * **Chez Scheme / Racket**：直接映射为原生 `lambda` 与应用，依赖语言规范强制保证的 TCO。
   * **RefC（久远的可能目标）**：基于引用计数（RC）管理闭包与环境帧生命周期；利用纯树状引用拓扑（除全局纸带 $\sigma$ 外无可变引用）天然无循环引用，无需 cycle collector。
2. **差分测试 Oracle**：所有编译后端的输出（$O$ 与最终纸带状态）均须与 **C CEK 解释器（`--no-opt` 纯 `ISZ` 模式、开启 `foldPure` 模式以及开启 `Intrinsic` 特化模式）** 保持逐字节一致。
