module LambdaBF

import Data.Fin
import Data.Vect

%default total

public export
data Prim : Type where
  PInc   : Prim  -- + : M -> ()
  PDec   : Prim  -- - : M -> ()
  PRight : Prim  -- > : M -> ()
  PLeft  : Prim  -- < : M -> ()
  POut   : Prim  -- . : M -> ()
  PIn    : Prim  -- , : M -> Nat
  PRead  : Prim  -- @ : M -> Nat
  PRunIO : Prim  -- runIO : (M -> a) -> ()

public export
data Term : Nat -> Type where
  Var   : Fin n -> Term n
  Lam   : Term (S n) -> Term n
  App   : Term n -> Term n -> Term n
  PrimC : Prim -> Term n
  Token : Term n

public export
data TokenFree : Term n -> Type where
  TFVar  : TokenFree $ Var i
  TFLam  : TokenFree body -> TokenFree $ Lam body
  TFApp  : TokenFree f -> TokenFree a -> TokenFree $ App f a
  TFPrim : TokenFree $ PrimC p

mutual
  public export
  data Value : Type where
    VClos  : {n : Nat} -> Term (S n) -> Env n -> Value
    VPrim  : Prim -> Value
    VToken : Value

  public export
  data Env : Nat -> Type where
    Nil  : Env Z
    (::) : Value -> Env n -> Env (S n)

public export
lookupEnv : Fin n -> Env n -> Value
lookupEnv FZ     (v :: _)  = v
lookupEnv (FS i) (_ :: vs) = lookupEnv i vs

-- 静态判断环境和值内部是否完全不含 Token
mutual
  public export
  data ValTokenFree : Value -> Type where
    VTFClos : TokenFree body -> EnvTokenFree env -> ValTokenFree (VClos body env)
    VTFPrim : ValTokenFree (VPrim p)

  public export
  data EnvTokenFree : Env n -> Type where
    ETFNil  : EnvTokenFree []
    ETFCons : ValTokenFree v -> EnvTokenFree vs -> EnvTokenFree (v :: vs)

-- 双向无限拉链纸带与外部 I/O 状态
public export
record MachineState where
  constructor MkState
  leftTape  : List Bits8
  currCell  : Bits8
  rightTape : List Bits8
  inStream  : List Bits8
  outStream : List Bits8
  ioActive  : Bool

-- 控台求值状态 (要么正在求值某个项，要么已归约为值)
public export
data Control : Type where
  Eval : {n : Nat} -> Term n -> Env n -> Control
  Ret  : Value -> Control

-- 完整小步状态配置
public export
record Config where
  constructor MkCfg
  ctrl  : Control
  state : MachineState

------------------------------------------------------------------------
-- 3. 辅助构造子与原语状态转移 (Church Encodings & Primitive Semantics)
------------------------------------------------------------------------

-- Unit = \x. x
public export
vUnit : Value
vUnit = VClos (Var FZ) []

-- Church Bool
public export
vBool : Bool -> Value
vBool True  = VClos (Lam (Var (FS FZ))) [] -- \t f. t
vBool False = VClos (Lam (Var FZ))      [] -- \t f. f

-- Church Nat (由 uint8 构造 n 层 f 应用)
buildNatBody : (k : Nat) -> Term 2
buildNatBody Z     = Var FZ
buildNatBody (S k) = App (Var (FS FZ)) (buildNatBody k)

public export
vNat : Bits8 -> Value
vNat b = VClos (Lam (buildNatBody (cast b))) []

-- 纸带左右移辅助
moveRight : MachineState -> MachineState
moveRight st = case st.rightTape of
  []      => { leftTape := st.currCell :: st.leftTape, currCell := 0, rightTape := [] } st
  r :: rs => { leftTape := st.currCell :: st.leftTape, currCell := r, rightTape := rs } st

moveLeft : MachineState -> MachineState
moveLeft st = case st.leftTape of
  []      => { leftTape := [], currCell := 0, rightTape := st.currCell :: st.rightTape } st
  l :: ls => { leftTape := ls, currCell := l, rightTape := st.currCell :: st.rightTape } st

-- 8 个基础 BF 原语的原子执行函数 (仅在 ioActive = True 且传入 VToken 时有效)
public export
execBF : Prim -> MachineState -> Maybe (Value, MachineState)
execBF PInc   st = Just (vUnit, { currCell := st.currCell + 1 } st)
execBF PDec   st = Just (vUnit, { currCell := st.currCell - 1 } st)
execBF PRight st = Just (vUnit, moveRight st)
execBF PLeft  st = Just (vUnit, moveLeft st)
execBF POut   st = Just (vUnit, { outStream := st.outStream ++ [st.currCell] } st)
execBF PRead  st = Just (vNat st.currCell, st)
execBF PIn    st = case st.inStream of
  []      => Just (vNat 0, { currCell := 0 } st)
  b :: bs => Just (vNat b, { currCell := b, inStream := bs } st)
execBF PRunIO _  = Nothing -- PRunIO 由专门的框架规则处理

------------------------------------------------------------------------
-- 4. 小步操作语义 (CBV Small-Step Operational Semantics)
------------------------------------------------------------------------

-- 为了严格按值调用 (CBV)，我们用单步上下文框架来规约 App
public export
data Step : Config -> Config -> Type where
  -- 变量查表
  SVar : Step (MkCfg (Eval (Var i) env) st)
              (MkCfg (Ret (lookupEnv i env)) st)

  -- Lambda 捕获环境形成闭包
  SLam : Step (MkCfg (Eval (Lam body) env) st)
              (MkCfg (Ret (VClos body env)) st)

  -- 原语与令牌直接返回为值
  SPrim  : Step (MkCfg (Eval (PrimC p) env) st)
                (MkCfg (Ret (VPrim p)) st)
  SToken : Step (MkCfg (Eval Token env) st)
                (MkCfg (Ret VToken) st)

  -- 函数应用: 1) 先把函数位置归约到值
  SAppFun : Step (MkCfg (Eval f env) st) (MkCfg (Eval f' env') st')
         -> Step (MkCfg (Eval (App f a) env) st)
                 (MkCfg (Eval (App f' a) env') st')

  -- 函数应用: 2) 函数已是值 vf，再把参数归约到值 (严格 CBV)
  SAppArg : Step (MkCfg (Eval a env) st) (MkCfg (Eval a' env') st')
         -> Step (MkCfg (Eval (App (PrimC p) a) env) st)
                 (MkCfg (Eval (App (PrimC p) a') env') st')

  -- (注: 若要把任意闭合项作为已归约值放回 Term，可在语法中加入 ValEmb : Value -> Term n，
  --  下面直接用嵌入值的语法使框架规则极简)

------------------------------------------------------------------------
-- 5. 改进版极简语法 (嵌入 Value 消除框架规则冗余，便于做归纳证明)
------------------------------------------------------------------------

public export
data Expr : Nat -> Type where
  EVal   : Value -> Expr n
  EVar   : Fin n -> Expr n
  ELam   : Term (S n) -> Expr n
  EApp   : Expr n -> Expr n -> Expr n
  EPrim  : Prim -> Expr n
  EToken : Expr n

public export
data EStep : Expr 0 -> MachineState -> Expr 0 -> MachineState -> Type where
  StepVar   : EStep (EVar i) env -- (闭合项 Fin 0 不可构造，直接绝迹!)
  -- 实际上闭合顶层表达式直接用 Env 0 = []，连 EVar 都无需出现：

-- 顶层闭合项小步规则 (干净无冗余，最适合做形式证明)
public export
data CStep : Expr 0 -> MachineState -> Expr 0 -> MachineState -> Type where
  CSLam   : CStep (ELam body) st (EVal (VClos body [])) st
  CSPrim  : CStep (EPrim p)   st (EVal (VPrim p))        st
  CSToken : CStep EToken      st (EVal VToken)           st

  -- CBV 上下文: 先算左侧，再算右侧
  CSAppL  : CStep e1 st e1' st'
         -> CStep (EApp e1 e2) st (EApp e1' e2) st'
  CSAppR  : CStep e2 st e2' st'
         -> CStep (EApp (EVal v1) e2) st (EApp (EVal v1) e2') st'

  -- Beta 归约 (需要从环境替换，或直接用 Closure 求值器；此处展示原语触发核心规则)
  CSPrimBF : (st.ioActive = True)
          -> (execBF p st = Just (vRes, st'))
          -> CStep (EApp (EVal (VPrim p)) (EVal VToken)) st (EVal vRes) st'

  -- runIO 核心边界：开启 ioActive，传入 VToken，执行完毕后抹除返回值并关闭锁
  -- (注: 完整版用 CEK 栈帧记录 runIO 作用域退出时机，保证锁的严格配对关闭)

------------------------------------------------------------------------
-- 6. 核心定理证明示例：求值确定性 (Determinism)
------------------------------------------------------------------------

-- 辅助引理：一旦表达式已经是 EVal，它不能再走任何 CStep
valCannotStep : CStep (EVal v) st e' st' -> Void
valCannotStep step impossible

-- 定理：对于任意状态与表达式，最多只有唯一的一条小步转移路径
export
cstepDeterministic : CStep e st e1 st1 -> CStep e st e2 st2 -> (e1 = e2, st1 = st2)
cstepDeterministic CSLam CSLam = (Refl, Refl)
cstepDeterministic CSPrim CSPrim = (Refl, Refl)
cstepDeterministic CSToken CSToken = (Refl, Refl)
cstepDeterministic (CSAppL s1) (CSAppL s2) with (cstepDeterministic s1 s2)
  cstepDeterministic (CSAppL s1) (CSAppL s2) | (Refl, Refl) = (Refl, Refl)
cstepDeterministic (CSAppL s1) (CSAppR _) = absurd (valCannotStep s1)
cstepDeterministic (CSAppL s1) (CSPrimBF _ _) = absurd (valCannotStep s1)
cstepDeterministic (CSAppR _) (CSAppL s2) = absurd (valCannotStep s2)
cstepDeterministic (CSAppR s1) (CSAppR s2) with (cstepDeterministic s1 s2)
  cstepDeterministic (CSAppR s1) (CSAppR s2) | (Refl, Refl) = (Refl, Refl)
cstepDeterministic (CSAppR s1) (CSPrimBF _ _) = absurd (valCannotStep s1)
cstepDeterministic (CSPrimBF _ _) (CSAppL s2) = absurd (valCannotStep s2)
cstepDeterministic (CSPrimBF _ _) (CSAppR s2) = absurd (valCannotStep s2)
cstepDeterministic (CSPrimBF _ eq1) (CSPrimBF _ eq2) =
  let pairEq = injective (trans (sym eq1) eq2)
  in (cong EVal (cong fst pairEq), cong snd pairEq)
